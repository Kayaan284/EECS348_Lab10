#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <algorithm>

struct BigDecimal {
    // sign: '+' for nonnegative, '-' for negative (zero is always '+')
    char sign = '+';
    std::string intPart = "0";   // digits only, no leading zeros after normalize (except "0")
    std::string fracPart = "";   // digits only, no trailing zeros after format (internal ops may pad)
};

static bool allDigits(const std::string& s) {
    for (char c : s) if (c < '0' || c > '9') return false;
    return true;
}

// Trim leading zeros in integer part; keep exactly "0" if all zeros.
static void trimInt(std::string& x) {
    size_t i = 0;
    while (i + 1 < x.size() && x[i] == '0') ++i;
    if (i > 0) x.erase(0, i);
}

// Trim trailing zeros in fractional part to present a canonical result.
static void trimFrac(std::string& x) {
    while (!x.empty() && x.back() == '0') x.pop_back();
}

// Compare magnitudes: return -1 if a<b, 0 if equal, +1 if a>b (ignoring signs).
static int cmpMagnitude(const BigDecimal& a, const BigDecimal& b) {
    // Compare integer length
    if (a.intPart.size() != b.intPart.size())
        return (a.intPart.size() < b.intPart.size()) ? -1 : 1;

    // Compare integer lexicographically
    if (a.intPart != b.intPart)
        return (a.intPart < b.intPart) ? -1 : 1;

    // Compare fractional by padding
    size_t n = std::max(a.fracPart.size(), b.fracPart.size());
    for (size_t i = 0; i < n; ++i) {
        char da = (i < a.fracPart.size() ? a.fracPart[i] : '0');
        char db = (i < b.fracPart.size() ? b.fracPart[i] : '0');
        if (da != db) return (da < db) ? -1 : 1;
    }
    return 0;
}

// Magnitude addition: c = |a| + |b|
static BigDecimal magAdd(BigDecimal a, BigDecimal b) {
    BigDecimal c;
    c.sign = '+'; // magnitude result is nonnegative

    // Pad fractional parts to same length
    size_t f = std::max(a.fracPart.size(), b.fracPart.size());
    a.fracPart.append(f - a.fracPart.size(), '0');
    b.fracPart.append(f - b.fracPart.size(), '0');

    // Add fractional from right to left
    std::string fsum(f, '0');
    int carry = 0;
    for (int i = (int)f - 1; i >= 0; --i) {
        int da = a.fracPart[i] - '0';
        int db = b.fracPart[i] - '0';
        int s = da + db + carry;
        fsum[i] = char('0' + (s % 10));
        carry = s / 10;
    }
    c.fracPart = fsum;

    // Add integer parts from right to left
    std::string ia = a.intPart, ib = b.intPart;
    // pad left with zeros
    if (ia.size() < ib.size()) ia.insert(0, ib.size() - ia.size(), '0');
    if (ib.size() < ia.size()) ib.insert(0, ia.size() - ib.size(), '0');

    std::string isum(ia.size(), '0');
    for (int i = (int)ia.size() - 1; i >= 0; --i) {
        int da = ia[i] - '0';
        int db = ib[i] - '0';
        int s = da + db + carry;
        isum[i] = char('0' + (s % 10));
        carry = s / 10;
    }
    if (carry) isum.insert(isum.begin(), char('0' + carry));

    c.intPart = isum;

    // Clean presentation
    trimInt(c.intPart);
    trimFrac(c.fracPart);
    if (c.intPart == "0" && c.fracPart.empty()) c.sign = '+'; // zero stays positive
    return c;
}

// Magnitude subtraction: assumes |a| >= |b|. Returns |a| - |b|.
static BigDecimal magSub(BigDecimal a, BigDecimal b) {
    BigDecimal c;
    c.sign = '+'; // magnitude result is nonnegative

    // Pad fractional parts
    size_t f = std::max(a.fracPart.size(), b.fracPart.size());
    a.fracPart.append(f - a.fracPart.size(), '0');
    b.fracPart.append(f - b.fracPart.size(), '0');

    // Subtract fractional (a - b) with borrow
    std::string fdiff(f, '0');
    int borrow = 0;
    for (int i = (int)f - 1; i >= 0; --i) {
        int da = (a.fracPart[i] - '0') - borrow;
        int db = (b.fracPart[i] - '0');
        if (da < db) { da += 10; borrow = 1; } else borrow = 0;
        fdiff[i] = char('0' + (da - db));
    }
    c.fracPart = fdiff;

    // Subtract integer with borrow
    std::string ia = a.intPart, ib = b.intPart;
    if (ia.size() < ib.size()) ia.insert(0, ib.size() - ia.size(), '0');
    if (ib.size() < ia.size()) ib.insert(0, ia.size() - ib.size(), '0');

    std::string idiff(ia.size(), '0');
    for (int i = (int)ia.size() - 1; i >= 0; --i) {
        int da = (ia[i] - '0') - borrow;
        int db = (ib[i] - '0');
        if (da < db) { da += 10; borrow = 1; } else borrow = 0;
        idiff[i] = char('0' + (da - db));
    }
    // No negative result expected if precondition holds.

    c.intPart = idiff;

    // Clean presentation
    trimInt(c.intPart);
    trimFrac(c.fracPart);
    if (c.intPart == "0" && c.fracPart.empty()) c.sign = '+';
    return c;
}

// Checks if s matches: ^[+-]?(?:\d+|\d+\.\d+)$
// (i.e., optional sign; digits; optional ".digits" but must have digits both sides if '.' present)
bool isValidDoubleString(const std::string& s) {
    if (s.empty()) return false;

    size_t i = 0;
    if (s[i] == '+' || s[i] == '-') {
        ++i;
        if (i == s.size()) return false; // only a sign is invalid
    }

    bool sawDigitLeft = false, sawDot = false, sawDigitRight = false;

    // read left digits
    size_t startDigits = i;
    while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) { ++i; }
    sawDigitLeft = (i > startDigits);

    if (i < s.size() && s[i] == '.') {
        sawDot = true; ++i;
        size_t startRight = i;
        while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) { ++i; }
        sawDigitRight = (i > startRight);
    }

    // nothing extra allowed
    if (i != s.size()) return false;

    if (!sawDigitLeft) return false;
    if (sawDot && !sawDigitRight) return false;
    return true;
}

// Convert a valid string into normalized BigDecimal (no leading zeros in int; no trailing zeros in frac).
BigDecimal parseToBigDecimal(const std::string& s) {
    BigDecimal x;

    size_t i = 0;
    if (s[i] == '+' || s[i] == '-') {
        x.sign = (s[i] == '-') ? '-' : '+';
        ++i;
    }

    // split at decimal if present
    size_t dot = s.find('.', i);
    std::string left = (dot == std::string::npos) ? s.substr(i) : s.substr(i, dot - i);
    std::string right = (dot == std::string::npos) ? ""          : s.substr(dot + 1);

    // Normalize integer
    x.intPart = left.empty() ? "0" : left;
    trimInt(x.intPart);

    // Normalize fractional (store as-is now; trim trailing zeros for canonical output)
    x.fracPart = right;
    trimFrac(x.fracPart);

    // zero normalization: if both parts zero/empty => sign '+'
    bool isZero = (x.intPart == "0" && x.fracPart.empty());
    if (isZero) x.sign = '+';

    return x;
}

// Render BigDecimal to minimal string (no '+' for positives, '-' for negatives, drop frac if empty)
std::string toString(const BigDecimal& x) {
    if (x.intPart == "0" && x.fracPart.empty()) return "0";
    std::string out;
    if (x.sign == '-') out.push_back('-');
    out += x.intPart;
    if (!x.fracPart.empty()) {
        out.push_back('.');
        out += x.fracPart;
    }
    return out;
}

BigDecimal addSigned(BigDecimal a, BigDecimal b) {
    if (a.sign == b.sign) {
        BigDecimal c = magAdd(a, b);
        c.sign = a.sign; // both same
        // if result zero, keep '+'
        if (c.intPart == "0" && c.fracPart.empty()) c.sign = '+';
        return c;
    }
    // signs differ: compute |a| ? |b|
    int cmp = cmpMagnitude(a, b);
    if (cmp == 0) {
        return BigDecimal{'+', "0", ""};
    } else if (cmp > 0) {
        BigDecimal c = magSub(a, b);
        c.sign = a.sign; // a had larger magnitude
        if (c.intPart == "0" && c.fracPart.empty()) c.sign = '+';
        return c;
    } else {
        BigDecimal c = magSub(b, a);
        c.sign = b.sign;
        if (c.intPart == "0" && c.fracPart.empty()) c.sign = '+';
        return c;
    }
}

int main(int argc, char* argv[]) {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);

    std::string path;
    if (argc >= 2) {
        path = argv[1];
    } else {
        std::cout << "Enter path to test case file: ";
        std::getline(std::cin, path);
    }

    std::ifstream fin(path);
    if (!fin) {
        std::cerr << "Error: cannot open file: " << path << "\n";
        return 1;
    }

    std::string line;
    int lineNo = 0;
    while (std::getline(fin, line)) {
        ++lineNo;
        if (line.empty()) continue;

        std::istringstream iss(line);
        std::string aStr, bStr;
        if (!(iss >> aStr >> bStr)) {
            std::cout << "Line " << lineNo << ": invalid format (need two tokens)\n";
            continue;
        }

        bool okA = isValidDoubleString(aStr);
        bool okB = isValidDoubleString(bStr);

        if (!okA || !okB) {
            if (!okA) std::cout << "Line " << lineNo << ": invalid number: " << aStr << "\n";
            if (!okB) std::cout << "Line " << lineNo << ": invalid number: " << bStr << "\n";
            continue;
        }

        BigDecimal A = parseToBigDecimal(aStr);
        BigDecimal B = parseToBigDecimal(bStr);
        BigDecimal C = addSigned(A, B);

        std::cout << "Line " << lineNo << ": " << toString(A)
                  << " + " << toString(B) << " = " << toString(C) << "\n";
    }

    return 0;
}