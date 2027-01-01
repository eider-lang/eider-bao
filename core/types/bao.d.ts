// What only bao has: `Bao`, and the modules `bao` and `bao:test`. `bao check` knows it by itself.
/// <reference types="node" />
declare module 'bao' {
  export interface ServerWebSocket<Data = undefined> {
    data: Data;
    readonly readyState: number;
    readonly remoteAddress: string;
    send(data: string | ArrayBuffer | ArrayBufferView): number;
    close(code?: number, reason?: string): void;
    terminate(): void;
    ping(data?: string | ArrayBufferView): number;
    subscribe(topic: string): void;
    unsubscribe(topic: string): void;
    isSubscribed(topic: string): boolean;
    /** To all others that are subscribed. */
    publish(topic: string, data: string | ArrayBuffer | ArrayBufferView): number;
  }
  export type Content = string | ArrayBuffer | ArrayBufferView | Blob | Response | Request;
  /** Writes a file piece by piece. */
  export interface FileSink { write(data: string | ArrayBuffer | ArrayBufferView): number; flush(): Promise<number>; end(error?: Error): Promise<number> }
  /** A file that is read when its content is asked for. */
  export interface BaoFile extends Blob {
    readonly name: string;
    readonly lastModified: number;
    exists(): Promise<boolean>;
    json(): Promise<any>;
    formData(): Promise<FormData>;
    slice(start?: number, end?: number, type?: string): BaoFile;
    stat(): Promise<import('node:fs').Stats>;
    delete(): Promise<void>;
    unlink(): Promise<void>;
    write(data: Content): Promise<number>;
    writer(): FileSink;
  }
  export type Pipe = 'pipe' | 'inherit' | 'ignore' | number | null;
  export interface SpawnOptions {
    cwd?: string;
    env?: Record<string, string | undefined>;
    stdin?: Pipe | ReadableStream | Blob | ArrayBuffer | ArrayBufferView | Response | Request;
    stdout?: Pipe;
    stderr?: Pipe;
    timeout?: number;
    signal?: AbortSignal;
    killSignal?: string | number;
    onExit?(process: Subprocess, code: number | null, signal: string | null): void;
  }
  export interface Subprocess extends AsyncDisposable {
    readonly pid: number;
    readonly stdin: { write(data: string | ArrayBuffer | ArrayBufferView): number; flush(): number; end(): number } | null;
    readonly stdout: ReadableStream<Uint8Array<ArrayBuffer>> | null;
    readonly stderr: ReadableStream<Uint8Array<ArrayBuffer>> | null;
    /** The same as `stdout`. */
    readonly readable: ReadableStream<Uint8Array<ArrayBuffer>> | null;
    /** The exit code, or 128 and the number of the signal. */
    readonly exited: Promise<number>;
    readonly exitCode: number | null;
    readonly signalCode: string | null;
    readonly killed: boolean;
    kill(signal?: string | number): void;
    ref(): void;
    unref(): void;
  }
  export interface BuildOptions {
    entrypoints: string[];
    /** Without it the files are only in memory. */
    outdir?: string;
    target?: 'browser' | 'bao' | 'node';
    format?: 'esm' | 'cjs' | 'iife';
    minify?: boolean | { whitespace?: boolean; syntax?: boolean; identifiers?: boolean };
    sourcemap?: boolean | 'none' | 'linked' | 'inline' | 'external';
    external?: string[];
    /** Files of their own for what `import()` loads and what several entry points share. */
    splitting?: boolean;
    /** JavaScript in place of global names. */
    define?: Record<string, string>;
    root?: string;
    /** Whether a failed build is an error; true unless given. */
    throw?: boolean;
    /** Builds again when a file changes, and tells `onBuild`. */
    watch?: boolean;
    onBuild?(output: BuildOutput): void | Promise<void>;
  }
  export interface BuildOutput {
    success: boolean;
    outputs: (Blob & { readonly path: string; readonly kind: 'entry-point' | 'chunk' | 'sourcemap' })[];
    logs: { level: 'error' | 'warning'; message: string }[];
    /** With `watch`. */
    stop?(): void | Promise<void>;
  }
  type Loader = 'js' | 'jsx' | 'ts' | 'tsx';
  /** TypeScript and JSX to JavaScript. Imports stay as they are written. */
  export class Transpiler {
    constructor(options?: { loader?: Loader; jsxImportSource?: string });
    transformSync(code: string | ArrayBuffer | ArrayBufferView, loader?: Loader): string;
    transform(code: string | ArrayBuffer | ArrayBufferView, loader?: Loader): Promise<string>;
  }
  export type RouteRequest = Request & { readonly params: Record<string, string> };
  export type Handler<Data> = (request: RouteRequest, server: Server<Data>) => Response | undefined | Promise<Response | undefined>;
  export type Route<Data> = Response | Blob | false | Handler<Data> | { [method in 'GET' | 'HEAD' | 'POST' | 'PUT' | 'DELETE' | 'PATCH' | 'OPTIONS']?: Handler<Data> | Response | Blob };
  type Pem = string | ArrayBuffer | ArrayBufferView | Blob | (string | ArrayBuffer | ArrayBufferView | Blob)[];
  export type Middleware<Data = undefined> = (request: RouteRequest, next: () => Promise<Response>, server: Server<Data>) => Response | undefined | void | Promise<Response | undefined | void>;
  export interface Server<Data = undefined> {
    readonly port: number;
    readonly hostname: string;
    readonly development: boolean;
    readonly id: string;
    readonly url: URL;
    /** Stops listening. With `true`, also closes the connections that are open. */
    stop(closeConnections?: boolean): Promise<void>;
    /** Other handlers or routes from now on. */
    reload(options: Partial<ServeOptions<Data>>): Server<Data>;
    fetch(request: Request | string): Promise<Response>;
    upgrade(request: Request, options?: { data?: Data; headers?: HeadersInit }): boolean;
    publish(topic: string, data: string | ArrayBuffer | ArrayBufferView): number;
    subscriberCount(topic: string): number;
    requestIP(request: Request): { address: string; port: number; family: string } | null;
  }
  export interface ServeOptions<Data> {
    port?: number;
    hostname?: string;
    /** The path of a Unix socket, instead of a port. */
    unix?: string;
    tls?: {
      cert: Pem; key: Pem;
      /** Asks clients for a certificate from the authorities in `ca`. */
      requestCert?: boolean; ca?: Pem; rejectUnauthorized?: boolean;
    };
    /** Several programs can listen at the same port. */
    reusePort?: boolean;
    development?: boolean;
    id?: string;
    /** Around routes and `fetch`, the first one outermost; an object is for some paths. */
    middleware?: Middleware<Data> | (Middleware<Data> | Record<string, Middleware<Data> | Middleware<Data>[]>)[];
    /** Compresses text, JSON and the like for clients that take it. */
    compress?: boolean;
    /** The most bytes of a request's body: 128 MB unless given. */
    maxRequestBodySize?: number;
    /** Seconds that an idle connection is kept, 0 for ever. */
    idleTimeout?: number;
    /** HTTP/2 beside HTTP/1.1; on with `tls` unless false. */
    http2?: boolean;
    /** Paths, with `:name` for a part and `*` for the rest. */
    routes?: Record<string, Route<Data>>;
    fetch?(request: Request, server: Server<Data>): Response | undefined | Promise<Response | undefined>;
    error?(error: unknown): Response | Promise<Response>;
    websocket?: {
      open?(ws: ServerWebSocket<Data>): void;
      message(ws: ServerWebSocket<Data>, message: string | Uint8Array): void;
      close?(ws: ServerWebSocket<Data>, code: number, reason: string): void;
      drain?(ws: ServerWebSocket<Data>): void;
    };
  }
  export function file(path: string | URL | number, options?: { type?: string }): BaoFile;
  export function write(to: string | URL | BaoFile, data: Content | (string | Blob)[], options?: { mode?: number; createPath?: boolean }): Promise<number>;
  export function spawn(command: string[], options?: SpawnOptions): Subprocess;
  export function spawnSync(command: string[], options?: SpawnOptions): { exitCode: number | null; signalCode?: string; success: boolean; stdout: Buffer; stderr: Buffer };
  /** Puts programs in one file each, as `bao build` does. */
  export function build(options: BuildOptions): Promise<BuildOutput>;
  export function gzipSync(data: string | ArrayBuffer | ArrayBufferView): Uint8Array<ArrayBuffer>;
  export function sleep(time: number | Date): Promise<void>;
  export function which(name: string, options?: { PATH?: string; cwd?: string }): string | null;
  export function escapeHTML(text: unknown): string;
  export const main: string;
  export function serve<Data = undefined>(options: ServeOptions<Data>): Server<Data>;
  export function gunzipSync(data: string | ArrayBuffer | ArrayBufferView): Uint8Array<ArrayBuffer>;
  export function nanoseconds(): number;
  export function inspect(value: unknown, options?: import('node:util').InspectOptions): string;
  export function deepEquals(a: unknown, b: unknown): boolean;
  export function fileURLToPath(url: string | URL): string;
  export function pathToFileURL(path: string): URL;
  /** The file that an import of `name` in the folder `from` leads to. */
  export function resolveSync(name: string, from: string): string;
  export const version: string;
  export const argv: string[];
  export const env: NodeJS.ProcessEnv;
  export const stdin: BaoFile;
  export const stdout: BaoFile;
  export const stderr: BaoFile;
}
declare var Bao: typeof import('bao');

declare module 'bao:test' {
  type Awaitable = void | Promise<void>;
  type Body = (done: (error?: unknown) => void) => Awaitable;
  type Options = number | { timeout?: number; retry?: number; repeats?: number };
  interface Each {
    <T extends readonly unknown[] | readonly [unknown]>(table: readonly T[]): (name: string, body: (...args: T) => Awaitable, options?: Options) => void;
    <T>(table: readonly T[]): (name: string, body: (value: T) => Awaitable, options?: Options) => void;
    (names: TemplateStringsArray, ...values: unknown[]): (name: string, body: (row: any) => Awaitable, options?: Options) => void;
  }
  interface Declare<B> {
    (name: string, body?: B, options?: Options): void;
    only: Declare<B>; skip: Declare<B>; todo: Declare<B>; failing: Declare<B>;
    if(condition: unknown): Declare<B>; skipIf(condition: unknown): Declare<B>; runIf(condition: unknown): Declare<B>; todoIf(condition: unknown): Declare<B>;
    concurrent: Declare<B>; serial: Declare<B>;
    each: Each;
  }
  export const describe: Declare<() => void>;
  export const test: Declare<Body>;
  export const it: Declare<Body>;
  export const suite: typeof describe; export const fdescribe: typeof describe; export const xdescribe: typeof describe;
  export const fit: typeof test; export const xit: typeof test; export const xtest: typeof test;
  export function setDefaultTimeout(ms: number): void;
  export function setSystemTime(time?: number | Date): void;
  /** Is only for what checks types: it does nothing when tests run. */
  export function expectTypeOf<T = any>(value?: T): any;
  export function beforeAll(body: Body, options?: Options): void;
  export function beforeEach(body: Body, options?: Options): void;
  export function afterEach(body: Body, options?: Options): void;
  export function afterAll(body: Body, options?: Options): void;
  export function onTestFinished(body: Body): void;
  interface Matchers<R> {
    not: Matchers<R>; resolves: Matchers<Promise<void>>; rejects: Matchers<Promise<void>>;
    toBe(expected: unknown): R; toEqual(expected: unknown): R; toStrictEqual(expected: unknown): R; toMatchObject(expected: object): R;
    toBeTruthy(): R; toBeFalsy(): R; toBeNull(): R; toBeUndefined(): R; toBeDefined(): R; toBeNaN(): R;
    toBeCloseTo(expected: number, digits?: number): R; toBeInstanceOf(type: unknown): R;
    toBeGreaterThan(expected: number | bigint): R; toBeGreaterThanOrEqual(expected: number | bigint): R; toBeLessThan(expected: number | bigint): R; toBeLessThanOrEqual(expected: number | bigint): R;
    toContain(item: unknown): R; toContainEqual(item: unknown): R; toHaveLength(length: number): R; toHaveProperty(path: string | (string | number)[], value?: unknown): R; toMatch(pattern: string | RegExp): R;
    toThrow(expected?: unknown): R; toThrowError(expected?: unknown): R; toThrowErrorMatchingSnapshot(hint?: string): R; toThrowErrorMatchingInlineSnapshot(snapshot?: string): R;
    toBeNil(): R; toBeTrue(): R; toBeFalse(): R; toBeString(): R; toBeNumber(): R; toBeBoolean(): R; toBeFunction(): R; toBeObject(): R; toBeSymbol(): R; toBeArray(): R; toBeDate(): R; toBeInteger(): R;
    toBeFinite(): R; toBePositive(): R; toBeNegative(): R; toBeOdd(): R; toBeEven(): R; toBeEmpty(): R;
    toBeArrayOfSize(size: number): R; toBeTypeOf(type: string): R; toBeWithin(low: number, high: number): R; toBeOneOf(list: Iterable<unknown>): R; toSatisfy(holds: (value: any) => unknown): R;
    toContainKey(key: string): R; toContainKeys(keys: string[]): R; toStartWith(text: string): R; toEndWith(text: string): R; toInclude(text: string): R;
    pass(message?: string): R; fail(message?: string): R;
    toHaveBeenCalled(): R; toHaveBeenCalledTimes(times: number): R; toHaveBeenCalledWith(...args: unknown[]): R; toHaveBeenLastCalledWith(...args: unknown[]): R; toHaveBeenNthCalledWith(n: number, ...args: unknown[]): R; toHaveBeenCalledOnce(): R;
    toHaveReturned(): R; toHaveReturnedTimes(times: number): R; toHaveReturnedWith(value: unknown): R; toHaveLastReturnedWith(value: unknown): R; toHaveNthReturnedWith(n: number, value: unknown): R;
    toMatchSnapshot(properties?: object | string, hint?: string): R; toMatchInlineSnapshot(properties?: object | string, snapshot?: string): R;
  }
  interface Shapes { any(type: unknown): any; anything(): any; objectContaining(sample: object): any; arrayContaining(sample: unknown[]): any; stringContaining(text: string): any; stringMatching(pattern: string | RegExp): any; closeTo(expected: number, digits?: number): any }
  export const expect: Shapes & { (value: unknown, label?: string): Matchers<void>; not: Omit<Shapes, 'any' | 'anything'>; extend(matchers: object): void; assertions(count: number): void; hasAssertions(): void; unreachable(message?: string): never; soft(value: unknown, label?: string): Matchers<void>; addSnapshotSerializer(serializer: object): void; addEqualityTesters(testers: unknown[]): void; getState(): any };
  type Fn = (...args: any[]) => any;
  export type Mock<F extends Fn> = F & {
    mock: { calls: Parameters<F>[]; results: { type: 'return' | 'throw' | 'incomplete'; value: any }[] };
    mockReturnValue(value: ReturnType<F>): Mock<F>; mockReturnValueOnce(value: ReturnType<F>): Mock<F>; mockResolvedValue(value: Awaited<ReturnType<F>>): Mock<F>; mockRejectedValue(error: unknown): Mock<F>;
    mockResolvedValueOnce(value: Awaited<ReturnType<F>>): Mock<F>; mockRejectedValueOnce(error: unknown): Mock<F>; mockReturnThis(): Mock<F>; mockName(name: string): Mock<F>; getMockName(): string;
    getMockImplementation(): F | undefined; mockImplementationOnce(body: F): Mock<F>; withImplementation(body: F, during: () => unknown): any;
    mockImplementation(body: F): Mock<F>; mockClear(): Mock<F>; mockReset(): Mock<F>; mockRestore(): void;
  };
  export const mock: { <F extends Fn>(body?: F): Mock<F>; module(name: string, make: () => object | Promise<object>): void | Promise<void>; restore(): void; clearAllMocks(): void };
  export function spyOn<T extends object, K extends keyof T>(object: T, name: K): Mock<T[K] & Fn>;
  export const jest: {
    fn<F extends Fn>(body?: F): Mock<F>; spyOn: typeof spyOn; mock(name: string, make?: () => object): void; clearAllMocks(): void; resetAllMocks(): void; restoreAllMocks(): void;
    useFakeTimers(options?: { now?: number | Date }): void; useRealTimers(): void; advanceTimersByTime(ms: number): void; advanceTimersByTimeAsync(ms: number): Promise<void>; runAllTimers(): void; runOnlyPendingTimers(): void; runAllTimersAsync(): Promise<void>; advanceTimersToNextTimer(steps?: number): void; clearAllTimers(): void; getTimerCount(): number; isFakeTimers(): boolean; getRealSystemTime(): number; now(): number; setTimeout(ms: number): void;
    doMock(name: string, make?: () => object): void; unmock(name: string): void; dontMock(name: string): void; requireActual(name: string): any; importActual<T = any>(name: string): Promise<T>; requireMock(name: string): any;
    mocked<T>(value: T): T extends Fn ? Mock<T> : T; isMockFunction(value: unknown): boolean; hoisted<T>(make: () => T): T; waitFor<T>(body: () => T | Promise<T>, options?: number | { timeout?: number; interval?: number }): Promise<T>;
    stubEnv(name: string, value: string | undefined): void; stubGlobal(name: string, value: unknown): void;
    setSystemTime(time?: number | Date): void;
  };
  export const vi: typeof jest;
}
