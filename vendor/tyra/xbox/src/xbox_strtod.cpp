// Real strtod/strtof/strtold for the Xbox build.
//
// nxdk's C library (PDCLib + xboxrt) only stubs these with assert(0): any
// float read from text (libc++'s `stream >> float`, std::stof, atof) reboots
// the console. This is a plain decimal parser: digits go into a 64-bit
// mantissa (19 significant digits, the rest only count towards the
// exponent), then the mantissa is scaled by exact powers of ten. Accurate to
// the last bit or two of a double, which is plenty for text asset files.
// Hexadecimal floats are not supported (nothing in the engine writes them).

#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstring>

namespace {

const double kPow10[] = {1e0,  1e1,  1e2,  1e3,  1e4,  1e5,  1e6,  1e7,
                         1e8,  1e9,  1e10, 1e11, 1e12, 1e13, 1e14, 1e15,
                         1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};

double scale10(double value, int exp) {
  // Large exponents are applied in steps of 1e22 (the largest exact one).
  while (exp > 22 && value != 0.0 && value < 1e308) {
    value *= 1e22;
    exp -= 22;
  }
  while (exp < -22 && value != 0.0) {
    value /= 1e22;
    exp += 22;
  }
  if (exp > 22) return value * 1e22;  // overflowed: stays infinite
  return exp >= 0 ? value * kPow10[exp] : value / kPow10[-exp];
}

bool matchWord(const char*& s, const char* word) {
  const char* p = s;
  for (; *word; ++word, ++p)
    if (std::tolower(static_cast<unsigned char>(*p)) != *word) return false;
  s = p;
  return true;
}

double parse(const char* nptr, char** endptr) {
  const char* s = nptr;
  while (std::isspace(static_cast<unsigned char>(*s))) ++s;
  bool negative = false;
  if (*s == '+' || *s == '-') negative = (*s++ == '-');

  double result = 0.0;
  const char* end = nptr;  // no conversion: endptr = nptr
  if (matchWord(s, "inf")) {
    matchWord(s, "inity");
    result = __builtin_huge_val();
    end = s;
  } else if (matchWord(s, "nan")) {
    if (*s == '(') {  // nan(chars)
      const char* p = s + 1;
      while (std::isalnum(static_cast<unsigned char>(*p)) || *p == '_') ++p;
      if (*p == ')') s = p + 1;
    }
    result = __builtin_nan("");
    end = s;
  } else {
    uint64_t mantissa = 0;
    int digits = 0, exp10 = 0;
    bool any = false;
    for (; *s >= '0' && *s <= '9'; ++s, any = true) {
      if (digits < 19) {
        mantissa = mantissa * 10 + (*s - '0');
        if (mantissa) ++digits;
      } else {
        ++exp10;
      }
    }
    if (*s == '.') {
      for (++s; *s >= '0' && *s <= '9'; ++s, any = true) {
        if (digits < 19) {
          mantissa = mantissa * 10 + (*s - '0');
          if (mantissa) ++digits;
          --exp10;
        }
      }
    }
    if (any) {
      end = s;
      if (*s == 'e' || *s == 'E') {
        const char* p = s + 1;
        bool expNegative = false;
        if (*p == '+' || *p == '-') expNegative = (*p++ == '-');
        if (*p >= '0' && *p <= '9') {
          int e = 0;
          for (; *p >= '0' && *p <= '9'; ++p)
            if (e < 100000) e = e * 10 + (*p - '0');
          exp10 += expNegative ? -e : e;
          end = p;
        }
      }
      result = scale10(static_cast<double>(mantissa), exp10);
      if (result == __builtin_huge_val() || (result == 0.0 && mantissa != 0))
        errno = ERANGE;
    }
  }
  if (endptr) *endptr = const_cast<char*>(end);
  return negative ? -result : result;
}

}  // namespace

extern "C" {

double strtod(const char* nptr, char** endptr) { return parse(nptr, endptr); }

float strtof(const char* nptr, char** endptr) {
  double d = parse(nptr, endptr);
  float f = static_cast<float>(d);
  if ((f == __builtin_huge_valf() || f == -__builtin_huge_valf()) &&
      d != __builtin_huge_val() && d != -__builtin_huge_val())
    errno = ERANGE;
  return f;
}

long double strtold(const char* nptr, char** endptr) {
  return parse(nptr, endptr);
}

// Pulled in by name from the link line, like _tyraXboxMemOpsLinked.
int tyraXboxStrtodLinked = 1;

}  // extern "C"
