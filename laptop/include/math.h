/* SPDX-License-Identifier: MIT */
/* Just enough of math.h for core/ to compile for a browser. device.js supplies
 * the functions that WebAssembly doesn't have. */
#ifndef PF_MATH_H
#define PF_MATH_H

float expf(float x);
float expm1f(float x);
float fmaxf(float x, float y);
float fminf(float x, float y);
float fmodf(float x, float y);
float powf(float x, float y);
#define sqrtf(x) __builtin_sqrtf(x)
#define truncf(x) __builtin_truncf(x)

#endif
