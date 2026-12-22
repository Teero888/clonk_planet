/* Floating point functions with the results of the original engine

   Network games run in lock-step: all computers have to calculate exactly the same. The original
   was compiled for the x87 floating point unit, set to double precision. Its sums and products
   are those of today's processors, but sines and arcs come out of it with a higher precision,
   and results are cut off to integers. The last bit matters: 10 * sin(30 degrees) is 4 or 5.

   The constants look odd because the original's compiler has merged them (2.0 * pi / 360.0 ...),
   they are taken from its program. */

#ifndef INC_StdMath
#define INC_StdMath

#include <math.h>
#include <stdint.h>

#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
#define STD_X87 1
#endif

#ifdef STD_X87

// Control words: double precision, round to nearest / cut off
const unsigned short StdX87Double = 0x027f, StdX87DoubleCut = 0x0e7f;

// (int) (sin or cos(iAngle * dFactor1 * dFactor2) * iRadius)
#define StdX87TrigInt(OP, iAngle, dFactor1, dFactor2, iRadius)                                                                                                                                          \
  unsigned short wOld;                                                                                                                                                                                 \
  long long iResult;                                                                                                                                                                                   \
  __asm__ __volatile__("fnstcw %1\n\tfldcw %6\n\tfildl %2\n\tfmull %3\n\tfmull %4\n\t" OP "\n\tfimull %5\n\tfldcw %7\n\tfistpll %0\n\tfldcw %1"                                                        \
                       : "=m"(iResult), "=m"(wOld)                                                                                                                                                     \
                       : "m"(iAngle), "m"(dFactor1), "m"(dFactor2), "m"(iRadius), "m"(StdX87Double), "m"(StdX87DoubleCut)                                                                              \
                       : "st", "st(1)", "st(2)", "st(3)", "st(4)", "st(5)", "st(6)", "st(7)");                                                                                                         \
  return (int)iResult

inline int StdSinInt(int iAngle, double dFactor1, double dFactor2, int iRadius) { StdX87TrigInt("fsin", iAngle, dFactor1, dFactor2, iRadius); }

inline int StdCosInt(int iAngle, double dFactor1, double dFactor2, int iRadius) { StdX87TrigInt("fcos", iAngle, dFactor1, dFactor2, iRadius); }

// (int) (atan2(iY, iX) * dFactor / dDivisor)
inline int StdAtanInt(int iY, int iX, double dFactor, double dDivisor) {
  unsigned short wOld;
  long long iResult;
  __asm__ __volatile__("fnstcw %1\n\tfldcw %6\n\tfildl %2\n\tfildl %3\n\tfpatan\n\tfmull %4\n\tfdivl %5\n\tfldcw %7\n\tfistpll %0\n\tfldcw %1"
                       : "=m"(iResult), "=m"(wOld)
                       : "m"(iY), "m"(iX), "m"(dFactor), "m"(dDivisor), "m"(StdX87Double), "m"(StdX87DoubleCut)
                       : "st", "st(1)", "st(2)", "st(3)", "st(4)", "st(5)", "st(6)", "st(7)");
  return (int)iResult;
}

// sin(dAngle) * dFactor1 * dFactor2, in this order
inline double StdSinMul(double dAngle, double dFactor1, double dFactor2) {
  unsigned short wOld;
  double dResult;
  __asm__ __volatile__("fnstcw %1\n\tfldcw %5\n\tfldl %2\n\tfsin\n\tfmull %3\n\tfmull %4\n\tfstpl %0\n\tfldcw %1"
                       : "=m"(dResult), "=m"(wOld)
                       : "m"(dAngle), "m"(dFactor1), "m"(dFactor2), "m"(StdX87Double)
                       : "st", "st(1)", "st(2)", "st(3)", "st(4)", "st(5)", "st(6)", "st(7)");
  return dResult;
}

// Rotate a point by a matrix: the original keeps the cosine in full precision for the y-coordinate
inline void StdRotate(int iAngle, double dFactor, int &rX, int &rY) {
  unsigned short wOld;
  double dAngle = iAngle * dFactor, dSin, dCos;
  int iX = rX, iY = rY;
  long long iResult;
  __asm__ __volatile__("fnstcw %1\n\tfldcw %7\n\tfldl %4\n\tfsin\n\tfstpl %2\n\tfldl %4\n\tfcos\n\tfstl %3\n\t"
                       "fimull %6\n\tfildl %5\n\tfmull %2\n\tfaddp\n\tfldcw %8\n\tfistpll %0\n\tfldcw %1"
                       : "=m"(iResult), "=m"(wOld), "=m"(dSin), "=m"(dCos)
                       : "m"(dAngle), "m"(iX), "m"(iY), "m"(StdX87Double), "m"(StdX87DoubleCut)
                       : "st", "st(1)", "st(2)", "st(3)", "st(4)", "st(5)", "st(6)", "st(7)");
  rX = (int)(dCos * iX + -dSin * iY);
  rY = (int)iResult;
}

#else

inline int StdSinInt(int iAngle, double dFactor1, double dFactor2, int iRadius) { return (int)(sin(iAngle * dFactor1 * dFactor2) * iRadius); }

inline int StdCosInt(int iAngle, double dFactor1, double dFactor2, int iRadius) { return (int)(cos(iAngle * dFactor1 * dFactor2) * iRadius); }

inline int StdAtanInt(int iY, int iX, double dFactor, double dDivisor) { return (int)(atan2((double)iY, (double)iX) * dFactor / dDivisor); }

inline double StdSinMul(double dAngle, double dFactor1, double dFactor2) { return sin(dAngle) * dFactor1 * dFactor2; }

inline void StdRotate(int iAngle, double dFactor, int &rX, int &rY) {
  double dAngle = iAngle * dFactor, dSin = sin(dAngle), dCos = cos(dAngle);
  int iX = rX, iY = rY;
  rX = (int)(dCos * iX + -dSin * iY);
  rY = (int)(dSin * iX + dCos * iY);
}

#endif

#endif
