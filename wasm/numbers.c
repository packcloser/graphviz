/* What Graphviz reads a number with, for the wasm library: strtod, atof and
 * sscanf, each compiled as the function of that name below (build.sh).
 *
 * C's own read "inf" and "nan" as numbers, and 1e300 and 1e-300 as they are
 * written. Graphviz takes what it reads for a size, a place or a factor and
 * computes with it, in some sixty places, with assertions that the results
 * are numbers and conversions of them to int: a value no drawing has stops
 * the library, or sends it to read outside what it allocated. Here such a
 * value is no number at all, as text that is none is not, and each reader
 * does with it what it does with that text. */
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

/* A number a drawing can have: finite, and when not 0 between 1e-100 and
 * the limit either side of it. */
static bool within(double v, double limit) {
  return isfinite(v) && (v == 0 || (fabs(v) >= 1e-100 && fabs(v) <= limit));
}

/* The limit is a million, which for a size is a million inches. */
static bool real(double v) { return within(v, 1e6); }

/* A place is written in the unit the layout reads it in, PSinputscale of
 * them to the inch (lib/common/globals.h): inches when that is not set, and
 * points for a graph that is laid out already (neato -n) or says
 * inputscale=72. The limit is the same million inches. */
extern double PSinputscale;
static bool a_place(double v) {
  return within(v, 1e6 * (PSinputscale > 0 ? PSinputscale : 1));
}

double gv_strtod(const char *s, char **end) {
  char *e;
  const double v = strtod(s, &e);
  if (e != s && !real(v)) {
    if (end != NULL) {
      *end = (char *)s;
    }
    return 0;
  }
  if (end != NULL) {
    *end = e;
  }
  return v;
}

double gv_atof(const char *s) { return gv_strtod(s, NULL); }

/* A limit on how long to work: one past a million is a million, an infinite
 * one too, where any other number past it is none. No number is 0, and a
 * limit of 0 is no work at all, which is not what a large limit asks for. */
double gv_limit(const char *s) {
  const double v = strtod(s, NULL);
  if (!isnan(v) && fabs(v) > 1e6) {
    return v > 0 ? 1e6 : -1e6;
  }
  return gv_atof(s);
}

/* An edge's weight: one past a million is a million, where any other number
 * past it is none. A heavier edge is still the heaviest, as it is in the
 * drawing upstream makes. */
double gv_weight(const char *s, char **end) {
  char *e;
  const double v = strtod(s, &e);
  if (e != s && isfinite(v) && v > 1e6) {
    if (end != NULL) {
      *end = e;
    }
    return 1e6;
  }
  return gv_strtod(s, end);
}

/* Whether the format converts to a floating-point number. */
static bool reads_a_double(const char *format) {
  for (const char *f = format; *f != '\0'; f++) {
    if (*f != '%') {
      continue;
    }
    f++;
    while (*f == '*' || isdigit((unsigned char)*f) || *f == 'l' || *f == 'L') {
      f++;
    }
    if (*f == '\0') {
      return false;
    }
    if (*f == 'f' || *f == 'e' || *f == 'g' || *f == 'a' || *f == 'F' ||
        *f == 'E' || *f == 'G' || *f == 'A') {
      return true;
    }
  }
  return false;
}

/* Whether every number written in s is one a drawing can have, by <real>. A
 * word that starts like "inf" or "nan" and goes on in letters is a word. */
static bool all_real(const char *s, bool (*real)(double)) {
  for (const char *p = s; *p != '\0';) {
    const bool starts = p == s || !(isalnum((unsigned char)p[-1]) ||
                                    p[-1] == '.' || p[-1] == '_');
    char *e;
    if (!starts) {
      p++;
      continue;
    }
    const double v = strtod(p, &e);
    if (e == p) {
      p++;
      continue;
    }
    const bool word = isalpha((unsigned char)*p) ||
                      ((*p == '+' || *p == '-') && isalpha((unsigned char)p[1]));
    if (word ? !isalpha((unsigned char)*e) : !real(v)) {
      return false;
    }
    p = e;
  }
  return true;
}

int gv_sscanf(const char *s, const char *format, ...) {
  if (reads_a_double(format) && !all_real(s, real)) {
    return 0;
  }
  va_list args;
  va_start(args, format);
  const int converted = vsscanf(s, format, args);
  va_end(args);
  return converted;
}

/* sscanf for the places a graph gives its nodes, edges, labels and boxes. */
int gv_sscanf_place(const char *s, const char *format, ...) {
  if (reads_a_double(format) && !all_real(s, a_place)) {
    return 0;
  }
  va_list args;
  va_start(args, format);
  const int converted = vsscanf(s, format, args);
  va_end(args);
  return converted;
}
