# Node's own tests on bao

Node v26.14.0's `test/parallel` and `test/module-hooks`, without the tests that need Node's internals or its experimental options, and those that skip themselves. `tests/nodejs/run.sh --all` writes this; the ones that pass are in `passing`, and CI runs them. `left` has the reason for each of the others.

| Module | Pass | Tests | |
|---|--:|--:|--:|
| assert | 9 | 13 | 69 % |
| async_hooks | 29 | 46 | 63 % |
| buffer | 55 | 63 | 87 % |
| child_process | 106 | 107 | 99 % |
| cluster | 78 | 79 | 98 % |
| console | 21 | 21 | 100 % |
| crypto | 122 | 145 | 84 % |
| dgram | 68 | 69 | 98 % |
| diagnostics_channel | 66 | 68 | 97 % |
| dns | 22 | 22 | 100 % |
| domain | 43 | 48 | 89 % |
| events | 31 | 33 | 93 % |
| fs | 357 | 366 | 97 % |
| http | 396 | 403 | 98 % |
| http2 | 252 | 262 | 96 % |
| https | 64 | 67 | 95 % |
| module | 142 | 158 | 89 % |
| net | 157 | 170 | 92 % |
| os | 6 | 6 | 100 % |
| path | 16 | 16 | 100 % |
| perf_hooks | 28 | 38 | 73 % |
| process | 130 | 159 | 81 % |
| querystring | 5 | 5 | 100 % |
| readline | 15 | 15 | 100 % |
| repl | 71 | 83 | 85 % |
| stream | 204 | 207 | 98 % |
| string_decoder | 3 | 4 | 75 % |
| test | 56 | 68 | 82 % |
| timers | 46 | 47 | 97 % |
| tls | 184 | 211 | 87 % |
| url | 14 | 14 | 100 % |
| util | 17 | 22 | 77 % |
| v8 | 2 | 12 | 16 % |
| vm | 54 | 72 | 75 % |
| web APIs | 53 | 54 | 98 % |
| webcrypto | 57 | 65 | 87 % |
| webstreams | 17 | 17 | 100 % |
| worker_threads | 109 | 129 | 84 % |
| zlib | 72 | 92 | 78 % |
| others | 202 | 335 | 60 % |
| **all** | 3379 | 3811 | 88 % |
