/* Fill N MiB with an address-derived pattern, then verify. Reports first mismatches. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
int main(int argc, char **argv)
{
	size_t mb = argc > 1 ? strtoul(argv[1], 0, 0) : 8, n = mb << 18, i, bad = 0;
	int pass, passes = argc > 2 ? atoi(argv[2]) : 2;
	uint32_t *p = malloc(n * 4);
	if (!p) { printf("malloc %zu MiB failed\n", mb); return 2; }
	for (pass = 0; pass < passes; pass++) {
		uint32_t k = pass ? 0xa5a5a5a5u : 0x12345678u;
		for (i = 0; i < n; i++) p[i] = (uint32_t)i * 2654435761u ^ k;
		for (i = 0; i < n; i++) {
			uint32_t w = (uint32_t)i * 2654435761u ^ k;
			if (p[i] != w && bad++ < 8)
				printf("mismatch at +0x%zx: %08x != %08x\n", i * 4, (unsigned)p[i], (unsigned)w);
		}
	}
	printf("memtest %zu MiB x%d: %s (%zu bad words)\n", mb, passes, bad ? "FAIL" : "ok", bad);
	return bad != 0;
}
