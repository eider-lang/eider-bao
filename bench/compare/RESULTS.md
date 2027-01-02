# bao beside Node, Bun and Deno

Measured on 2027-01-02 with `bench/compare/run.py`: bao 0.0.20, Node 26.15.1, Bun 1.5.0, Deno 2.9.10, each the newest stable
version. Fedora 45 virtual machine with 8 vCPUs, which shares its computer with others. All get the same program and take turns;
the numbers are medians. They compare within a row, not with other machines.

## Starting

25 runs each, from start to end, and the most memory used.

| Start to end | bao | node | bun | deno |
|---|---:|---:|---:|---:|
| hello in JavaScript | 18.1 ms, 46 MB | 20.7 ms, 46 MB | 3.4 ms, 22 MB | 14.5 ms, 28 MB |
| hello in TypeScript | 18.4 ms, 46 MB | 37.4 ms, 60 MB | 3.7 ms, 22 MB | 14.3 ms, 28 MB |
| a program that imports express, zod and lodash | 127.4 ms, 69 MB | 103.4 ms, 80 MB | 52.9 ms, 49 MB | 82.6 ms, 65 MB |

## Serving

HTTP/1.1 on loopback, 64 connections that stay open, 3 runs of 2 seconds. Text answers with the path; JSON reads a body of 20
items and answers with their number. Node's own server is `node:http`. With "all CPUs" the load generator shares six of the
eight with the server, so these rows say less about a machine that only serves.

| Requests a second, CPU time of each, memory | bao | node | bun | deno |
|---|---:|---:|---:|---:|
| own server, one CPU, text | 133,427/s, 7.5 us, 89 MB | 96,204/s, 10.4 us, 81 MB | 165,016/s, 6.0 us, 34 MB | 153,054/s, 6.5 us, 48 MB |
| own server, one CPU, JSON in and out | 107,768/s, 9.3 us, 93 MB | 61,045/s, 16.5 us, 83 MB | 117,872/s, 8.4 us, 36 MB | 114,306/s, 8.7 us, 49 MB |
| own server, all CPUs, text | 229,394/s, 19.1 us, 108 MB | 100,990/s, 10.1 us, 90 MB | 162,612/s, 6.2 us, 33 MB | 153,328/s, 6.5 us, 49 MB |
| own server, all CPUs, JSON in and out | 150,274/s, 28.8 us, 97 MB | 63,032/s, 16.4 us, 91 MB | 121,614/s, 8.4 us, 36 MB | 115,154/s, 8.7 us, 48 MB |
| node:http, one CPU, text | 91,493/s, 11.0 us, 127 MB | 100,707/s, 9.9 us, 82 MB | 125,340/s, 8.0 us, 53 MB | 80,380/s, 12.5 us, 89 MB |
| node:http, one CPU, JSON in and out | 61,170/s, 16.5 us, 128 MB | 63,695/s, 15.8 us, 83 MB | 92,024/s, 10.9 us, 59 MB | 60,308/s, 16.6 us, 82 MB |
| node:http, all CPUs, text | 94,044/s, 11.5 us, 119 MB | 98,431/s, 10.5 us, 89 MB | 132,124/s, 8.2 us, 72 MB | 80,204/s, 13.3 us, 101 MB |
| node:http, all CPUs, JSON in and out | 65,200/s, 17.3 us, 120 MB | 62,756/s, 16.7 us, 91 MB | 92,772/s, 11.8 us, 77 MB | 61,548/s, 17.1 us, 89 MB |

With all CPUs bao's connections run on several of them, so it answers most and uses two to three times the CPU time for each request.

## Work in JavaScript

`work.mjs`: the best of up to 30 runs in a program, and the median of three programs.

| Work | bao | node | bun | deno |
|---|---:|---:|---:|---:|
| numbers (n-body) | 10.0 ms | 8.7 ms | 10.0 ms | 9.6 ms |
| sort and group 50,000 objects | 1.9 ms | 2.4 ms | 1.8 ms | 2.2 ms |
| regular expressions, 17 MB | 3.1 ms | 4.6 ms | 2.5 ms | 4.3 ms |
| JSON.parse, 4 MB | 11.1 ms | 16.7 ms | 8.1 ms | 13.9 ms |
| JSON.stringify, 4 MB | 6.4 ms | 8.1 ms | 3.7 ms | 9.4 ms |
| SHA-256, 32 MB | 13.6 ms | 13.5 ms | 13.5 ms | 13.5 ms |
| gzip, 4 MB | 33.1 ms | 30.8 ms | 6.6 ms | 24.7 ms |
| gunzip, 4 MB | 6.0 ms | 3.2 ms | 0.9 ms | 3.0 ms |
| readFileSync, 4 KB, 5,000 times | 37.5 ms | 20.4 ms | 16.5 ms | 24.7 ms |
| readFile, 4 KB, 5,000 times | 48.3 ms | 7.9 ms | 5.3 ms | 58.7 ms |
| start a program, 50 times | 29.3 ms | 156.9 ms | 19.2 ms | 31.5 ms |

## Installing and bundling

The 76 packages of `tests/npm` and what they need: `node_modules` removed before each of 5 runs. The first time is a single run.

| Installing | bao | npm | bun | deno |
|---|---:|---:|---:|---:|
| with what is cached, and a lock file | 469 ms | 4,030 ms | 31 ms | 114 ms |
| the first time, once, from the network | 12,430 ms | 25,923 ms | 14,936 ms | 13,497 ms |

9 runs of the whole command, and the size of the output. Each output was run and printed the same.

| Bundling, minified | bao | bun | deno | esbuild |
|---|---:|---:|---:|---:|
| react-dom | 24 ms, 235 KB | 11 ms, 226 KB | 47 ms, 234 KB | 44 ms, 234 KB |
| three | 74 ms, 89 KB | 31 ms, 255 KB | 172 ms, 255 KB | 90 ms, 255 KB |
| prettier | 167 ms, 5,000 KB | 52 ms, 4,979 KB | 345 ms, 5,008 KB | 145 ms, 5,008 KB |

## Where bao is behind most

- `readFile`: 6 times Node's time. `readFileSync` and `gunzip` take nearly twice as long as Node's.
- Installing what is cached: 15 times Bun's time.
- Starting: 5 times Bun's time, and a program that imports packages starts later than with any of the others.
- Memory of a server: about 1.6 to 3.3 times Bun's.
