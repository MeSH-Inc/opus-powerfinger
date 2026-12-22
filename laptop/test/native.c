/* SPDX-License-Identifier: MIT */
/* Runs core/ without a browser: eight numbers in on each line, six out. The
 * maths is rounded as a browser rounds it, so the answers can be compared
 * exactly. Rounded the usual way, a count sometimes comes a step early or late. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>

float expf(float x) { return (float)exp((double)x); }
float expm1f(float x) { return (float)expm1((double)x); }
float exp2f(float x) { return (float)exp2((double)x); }
float powf(float x, float y) { return (float)pow((double)x, (double)y); }

void reset(void);
const int32_t *step(int32_t dx, int32_t dy, int32_t wheel, int32_t pressed,
		    int32_t speed, int32_t steady, int32_t hold_still,
		    int32_t elapsed_ms);

int main(void)
{
	int in[8];

	reset();
	while (scanf("%d %d %d %d %d %d %d %d", &in[0], &in[1], &in[2], &in[3],
		     &in[4], &in[5], &in[6], &in[7]) == 8) {
		const int32_t *out = step(in[0], in[1], in[2], in[3], in[4],
					  in[5], in[6], in[7]);

		printf("%d %d %d %d %d %d\n", (int)out[0], (int)out[1],
		       (int)out[2], (int)out[3], (int)out[4], (int)out[5]);
	}
	return 0;
}
