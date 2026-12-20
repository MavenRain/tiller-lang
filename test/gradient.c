/* No evaluator or Tiller arithmetic headers. These samples are also
 * compared byte for byte to the checked CLI by the fixture driver. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void require(int ok, const char *message) {
  if (!ok) {
    fprintf(stderr, "gradient: %s\n", message);
    exit(1);
  }
}

static void samples(const char *path, int *values, unsigned n) {
  char line[2048], *s;
  unsigned i = 0;
  FILE *f = fopen(path, "rb");
  require(f && fgets(line, sizeof(line), f) && fgetc(f) == EOF && !ferror(f) && !fclose(f), path);
  s = line;
  while ((s = strstr(s, "\"raw\":[")) != NULL) {
    s += 7;
    do {
      char *end;
      long x = strtol(s, &end, 10);
      require(i < n && end != s && x >= -32768 && x <= 32767, "lane");
      values[i++] = (int)x;
      s = end;
    } while (*s++ == ',');
    require(s[-1] == ']', "array end");
  }
  require(i == n, "lane count");
}

static double grid(double x) { return nearbyint(x * 256) / 256; }

static double objective(double x, double y) {
  return grid(x*y) + grid(grid(x*x) / 2) - grid(y / 3);
}

int main(void) {
  int p[2], t[7], a[7];
  int knots[] = {-5,-4,-1,0,3,4,5};
  int slopes[] = {-2,3,6};
  double x = 57.0/256, y = -311.0/256, seed = 179.0/256, h = 0.125;
  double exact[] = {seed*(x+y), seed*(x-1.0/3)};
  double rounded[2], worst = 0, finite = 0;
  unsigned i;
  samples("test/s8/analytic.run.json", p, 2);
  /* For (uv, uv+u^2, v/(-2)-u, -v) at (1.5,-0.5) with
   * sensitivity (2,-1,0.5,-2), contract the analytic Jacobian. */
  require(p[0] == 256*(2*(-0.5) - (-0.5+3) - 0.5) &&
          p[1] == 256*(3 - 1.5 - 0.25 + 2), "polynomial pullback");
  samples("test/s8/tables.run.json", t, 7);
  for (i = 0; i < 7; i++) {
    int z = knots[i], g = z < -4 || z > 4 ? 0 : slopes[(z+4)/4];
    require(t[i] == (i == 3 ? -2*g : g), "table derivative");
  }
  samples("test/s8/finite.run.json", a, 7);
  rounded[0] = grid(seed*y) + 2*grid(grid(seed/2)*x);
  rounded[1] = grid(seed*x) + grid(-seed/3);
  require(a[0] == 256*objective(x, y), "loss");
  for (i = 0; i < 2; i++) {
    int lo = a[3+2*i], hi = a[4+2*i];
    double dx = i ? 0 : h, dy = i ? h : 0, g = a[1+i]/256.0;
    double fd = seed*(hi-lo)/(512*h);
    require(lo == 256*objective(x-dx, y-dy) && hi == 256*objective(x+dx, y+dy),
            "independent perturbed losses");
    require(g == rounded[i], "rounded adjoint");
    worst = fmax(worst, fabs(g-exact[i]));
    finite = fmax(finite, fabs(g-fd));
  }
  require(worst < 0.003 && finite < 0.005, "error bound");
  printf("s8 gradient: analytic max_abs=%.12g central_difference=%.12g step=%.3f\n",
         worst, finite, h);
  return 0;
}
