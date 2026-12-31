# Bundler results

`bao build` against esbuild and Bun, measured on 2026-12-31 with `bench/bundle/run.sh 5`: medians of
5 runs of the whole command. Fedora 44 virtual machine with 8 vCPUs and nothing else running.
esbuild 0.28.2, Bun 1.5.0. The programs are those of `tests/npm`; sizes are in bytes.

| Program | Tool | Minified | gzip | Time | |
|---|---|---:|---:|---:|---|
| react | bao | 235562 | 70911 | 23.0 ms |  |
| react | esbuild | 233476 | 70067 | 17.5 ms |  |
| react | bun | 233265 | 70989 | 12.1 ms |  |
| vue | bao | 677354 | 217133 | 56.4 ms |  |
| vue | esbuild | 664604 | 212893 | 43.3 ms |  |
| vue | bun | 673708 | 213221 | 24.1 ms |  |
| d3 | bao | 76935 | 24066 | 23.6 ms |  |
| d3 | esbuild | 285804 | 96593 | 20.5 ms |  |
| d3 | bun | 133254 | 43957 | 11.6 ms |  |
| three | bao | 324636 | 73077 | 67.8 ms |  |
| three | esbuild | 763996 | 195380 | 69.2 ms |  |
| three | bun | 315294 | 71841 | 33.3 ms |  |
| rxjs | bao | 151862 | 31470 | 23.6 ms |  |
| rxjs | esbuild | 146966 | 32947 | 18.9 ms |  |
| rxjs | bun | 147858 | 33072 | 11.2 ms |  |
| zod | bao | 390733 | 92035 | 26.6 ms |  |
| zod | esbuild | 461819 | 94831 | 17.3 ms |  |
| zod | bun | 90760 | 25832 | 11.2 ms |  |
| effect | bao | 127445 | 46648 | 64.9 ms |  |
| effect | esbuild | 967079 | 323985 | 67.0 ms |  |
| effect | bun | 121283 | 40996 | 32.4 ms |  |
| date-fns | bao | 24848 | 7312 | 22.2 ms |  |
| date-fns | esbuild | 82535 | 21529 | 22.7 ms |  |
| date-fns | bun | 28494 | 8095 | 11.6 ms |  |
| lodash | bao | 74202 | 26411 | 19.4 ms |  |
| lodash | esbuild | 73780 | 26412 | 18.4 ms |  |
| lodash | bun | 74404 | 26443 | 11.5 ms |  |
| express | bao | 615335 | 236676 | 25.2 ms |  |
| express | esbuild | 823691 | 275374 | 19.8 ms |  |
| express | bun | 610571 | 238663 | 11.8 ms |  |
| prettier | bao | 5002291 | 1552403 | 163.4 ms |  |
| prettier | esbuild | 5010310 | 1553716 | 120.7 ms |  |
| prettier | bun | 4981397 | 1553129 | 54.7 ms |  |
| @babel/core | bao | 1054503 | 276789 | 55.1 ms |  |
| @babel/core | esbuild | 1043319 | 274713 | 43.0 ms |  |
| @babel/core | bun | 1053561 | 274807 | 24.7 ms |  |
| all, --splitting | bao | 22014082 | 6306927 | 1782.8 ms | 75 of 76 work |
| all, --splitting | esbuild | 24382768 | 6949047 | 946.8 ms | 68 of 76 work |
| all, --splitting | bun | 21602822 | 6201105 | 325.6 ms | 76 of 76 work |

- **Size.** Against esbuild, bao's output is smaller for seven of the twelve programs (prettier
  0.2%, zod 15%, express 25%, three 58%, date-fns 70%, d3 73%, effect 87%) and 0.6% to 3.3% larger for the other five.
  After gzip the difference for those five is at most 2%, and rxjs is smaller.
- **Unused parts of `await import()`.** The programs of `tests/npm` load packages with
  `const d3 = await import('d3')`. bao and Bun look at which members of `d3` are used and leave out the
  rest; esbuild keeps the whole package. zod is the one of the twelve where bao keeps much more than Bun.
- **With static imports** the sizes in bytes are:

  | Program | bao | esbuild | Bun |
  |---|---:|---:|---:|
  | `import * as d3`, three functions | 45,934 | 45,829 | 46,162 |
  | `import { z } from 'zod'` | 85,463 | 453,926 | 81,634 |
  | `import { Vector3 } from 'three'` | 88,058 | 253,331 | 253,703 |
  | `import { format } from 'date-fns'` | 19,965 | 19,637 | 20,156 |
  | `import { Effect } from 'effect'` | 89,296 | 96,993 | 30,922 |

- **Time.** For one program bao takes from 1.0 to 1.5 times as long as esbuild, and 1.7 to 3.0 times as
  long as Bun, the fastest. bao reads and rewrites the files of a program in parallel; how they fit
  together, and writing the output, is work for one core.
- **All programs with `--splitting`** (4,758 modules): bao takes 1.8 s, esbuild 0.9 s and Bun 0.3 s.
- **What does not work.** bao: sass, which looks at the names of its functions; it works with
  `--minify-whitespace`. esbuild: dotenv, eslint, immutable, mobx, react, rxjs, undici and vue,
  under Node too, because `import()` of a CommonJS package in another file gives only `default`.
