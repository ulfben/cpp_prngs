"""Builds and runs the statistical tests. Needs Python 3.9+, CMake 3.21+, Git and a C++17 compiler.

    python run.py quick              a few minutes: every kind of test in miniature, always from the start
    python run.py full               many days: everything behind docs/engine-quality.md, and a bit more
    python run.py full --only=TEXT   just the tests with TEXT in their name, like --only=practrand/PCG32
    python run.py full --list        list the tests and run nothing
    python run.py full --status      show the results so far and run nothing

A full run can be stopped with Ctrl+C at any time. Start it again and it continues: finished tests are
kept, and the ones that were running start over. If an engine's output has changed since, its tests run again.

The results end up in build/results/, one log per test and a summary.md. The exit code is 0 if everything went
as expected, which includes that the known-bad generators fail.
"""
import argparse, collections, concurrent.futures, hashlib, os, pathlib, re, shutil, subprocess, sys, tempfile, threading, time

HERE = pathlib.Path(__file__).resolve().parent
BUILD = HERE / "build"
BIN = BUILD / "bin"
WINDOWS = os.name == "nt"
CPUS = os.cpu_count() or 4

ENGINES = ["Konadare192", "Mwc8", "Mx3", "PCG32", "QuarkBurst64", "RomuDuoJr", "Sirius64",
           "SmallFast16", "SmallFast32", "SmallFast64", "Xoshiro256SS"]
MIXERS = ["murmur3", "mix", "variant13", "splitmix64", "RomuDuoJr-x", "RomuDuoJr-y",
          "Konadare192-a", "Konadare192-b", "Konadare192-c"]
# The seeds behind the published SmallFast16 and SmallFast8 results.
SEEDS_16 = ["1", "2", "3", "4", "0xbadc", "0xdeadbeef", "0x3c6ef372fe94f82a", "0x78dde6e5fd29f054",
            "0x9e3779b97f4a7c15", "0xdaa66d2c7ddf743f"]
SEEDS_8 = SEEDS_16 + ["0x1715609f7c746c69", "0x2e2ac13ef8e8d8d2", "0x538454127b096493", "0x6a99b4b1f77dd0fc",
                      "0x8d12e6b76c84d11", "0x8ff34785799e5cbd", "0xa708a824f612c926", "0xb54cda58fbbee87e",
                      "0xcc623af8783354e7", "0xf1bbcdcbfa53e0a8"]

# name:   GROUP/ENGINE, also the path of the log
# feed:   arguments to the feeder, or None for a test that loads the engine as a plugin
# expect: "pass", "fail", or None when there is no earlier result to compare with
Test = collections.namedtuple("Test", "name feed command expect")


# --- What to run ---------------------------------------------------------------------------------

def practrand(name, feed, size, expect="pass", rrc=False):
    """size and the first report are powers of two, in bytes."""
    options = ["-tf", "2", "-tlmin", "14"] if rrc else ["-tlmin", "20", "-multithreaded"]
    return Test(name, feed, ["RNG_test", f"stdin{widths()[feed[1]]}", *options, "-tlmax", str(size)], expect)


def smokerand(battery, engine, expect="pass"):
    # A fixed seed, so that the test can be repeated.
    return Test(f"smokerand-{battery}/{engine}", None,
                ["smokerand", battery, plugin(engine), f"--nthreads={min(8, CPUS)}", f"--seed={battery}-1"], expect)


def testu01(battery, engine, expect="pass", test=None, seed=1):
    # The number of threads decides which test gets which part of the output, so other numbers give other p-values.
    command = ["smokerand", "s=" + plugin("testu01_plugin"), plugin(engine), f"--batparam={battery}",
               f"--nthreads={1 if test else 6}", f"--seed={battery}-{seed}"]
    if widths()[engine] == 64:
        command.append("--filter=interleaved32")  # TestU01 reads 32 bits at a time; this gives it both halves
    if test:
        command.append(f"--testid={test}")
    name = f"{battery.lower()}/{engine}" + (f"-test{test}-seed{seed}" if test else "")
    return Test(name, None, command, expect)


def quick_tests():
    """[(CPU cores each test keeps busy, [tests])]"""
    size = 28
    feeds = [practrand("practrand/SmallFast8", ["sequence", "SmallFast8", "1"], size, "fail")]
    feeds += [practrand(f"practrand/{e}", ["sequence", e, "1"], size) for e in ENGINES]
    for mode in "first", "turns":
        feeds.append(practrand(f"seeds-{mode}/WeakSeeding", [mode, "WeakSeeding"], size, "fail"))
        feeds += [practrand(f"seeds-{mode}/{e}", [mode, e], size) for e in ENGINES + ["PCG32Streams"]]
    batteries = []
    for make, battery in (smokerand, "express"), (testu01, "SmallCrush"):
        batteries += [make(battery, "WeakSeeding", "fail")] + [make(battery, e) for e in ENGINES]
    return [(5, feeds), (6, batteries)]


def full_tests():
    seeding = []
    for mode in "first", "turns":
        seeding.append(practrand(f"seeds-{mode}/WeakSeeding", [mode, "WeakSeeding"], 36, "fail"))
        for e in ENGINES + ["PCG32Streams"]:
            known = "fail" if (mode, e) == ("first", "RomuDuoJr") else "pass"  # at 2^30 bytes
            seeding.append(practrand(f"seeds-{mode}/{e}", [mode, e], 36, known))

    batteries = [smokerand(b, e) for b in ("express", "brief", "default", "full") for e in ENGINES]
    batteries += [smokerand(b, "SmallFast8", "pass" if b == "express" else "fail") for b in ("express", "brief", "default", "full")]

    long = [practrand(f"practrand/SmallFast8-{s}", ["sequence", "SmallFast8", s], 30, "fail") for s in SEEDS_8]
    long += [practrand(f"practrand/SmallFast16-{s}", ["sequence", "SmallFast16", s], 42, "fail") for s in SEEDS_16]  # at 2^35
    for e in ENGINES:
        if e == "Mwc8":
            sizes = [("1", 43), ("2", 42)]
        elif e == "Mx3":
            sizes = [("1", 42)]
        elif e == "SmallFast16":
            continue
        else:
            sizes = [("1", 40), ("2", 42)]
        long += [practrand(f"practrand/{e}-{s}", ["sequence", e, s], size, "fail" if size == 43 else "pass") for s, size in sizes]

    crush = [testu01("BigCrush", e, "fail" if e == "SmallFast8" else "pass") for e in ["SmallFast8"] + ENGINES]

    rrc = []
    expected = {"murmur3": "fail", "mix": "pass"}
    patterns = [(str(rev), str(rot), str(inv)) for inv in (0, 1) for rev in (0, 1) for rot in range(64)]
    for mode, names in ("mixer", MIXERS), ("pattern", ENGINES):
        for n in names:
            rrc += [practrand(f"rrc-{mode}-{n}/rev{a}-rot{int(b):02}-inv{c}", [mode, n, a, b, c], 32,
                              expected.get(n) if mode == "mixer" else None, rrc=True) for a, b, c in patterns]
    return [(5, seeding), (8, batteries), (5, long), (CPUS, crush), (2, rrc)]


# --- Reading the logs ----------------------------------------------------------------------------

def verdict(test, text):
    """(failed, what happened), or None if the test didn't finish."""
    if test.command[0] == "RNG_test":
        reached = re.findall(r"^length=.*\(2\^([\d.]+) bytes\)", text, re.M)
        if not reached:
            return None
        failures = [line.split()[0] for line in text.splitlines() if re.search(r"\bFAIL\b", line)]
        if failures:
            return True, f"FAIL at 2^{reached[-1]} bytes ({failures[0]})"
        if float(reached[-1]) < int(test.command[-1]):
            return None
        doubts = len(re.findall(r"(?<!mildly )suspicious", text, re.I))
        return False, f"no failures to 2^{reached[-1]} bytes" + (f", {doubts} suspicious" if doubts else "")
    if "s=testu01_plugin" in test.command[1]:
        found = p_values(text)
        single = any(a.startswith("--testid") for a in test.command)
        if not single and len(found) != (160 if "BigCrush" in test.command[3] else 15) or not found:
            return None
        failed = sorted({number for number, _, edge in found if edge < 1e-10})
        odd = sorted({f"test {number}, {name}: {edge:.1e} from 0 or 1" for number, name, edge in found if 1e-10 <= edge < 1e-3})
        what = f"FAIL in test {', '.join(map(str, failed))}" if failed else "no failures"
        return bool(failed), what + (f"; odd: {'; '.join(odd)}" if odd else "")
    counts = {k: re.findall(rf"^{k}:\s+(\d+)", text, re.M) for k in ("Suspicious", "Failed")}
    if not all(counts.values()):
        return None
    failed, doubts = int(counts["Failed"][-1]), int(counts["Suspicious"][-1])
    return failed > 0, (f"FAIL in {failed} tests" if failed else "no failures") + (f", {doubts} suspicious" if doubts else "")


def p_values(text):
    """[(test number, test name, distance from 0 or 1)] from the report that the TestU01 plugin writes."""
    found = []
    for line in text.partition("--- report.txt ---")[2].splitlines():
        m = re.match(r"\s*(\d+)\s+(.+?)\s+(1\s*-\s*eps1?|eps|1\s*-\s*[\d.]+(?:e-?\d+)?|[\d.]+(?:e-?\d+)?)\s*$", line)
        if m:
            p = m[3].replace(" ", "")
            edge = 0.0 if "eps" in p else float(p[2:]) if p.startswith("1-") else min(float(p), 1 - float(p))
            found.append((int(m[1]), m[2], edge))
        elif line.startswith("====="):
            continue
        elif found and not line.strip():
            break  # a second table repeats the odd ones
    return found


# --- Running -------------------------------------------------------------------------------------

def plugin(name):
    return name + (".dll" if WINDOWS else ".so")


def full_path(word):
    """The logs show short names; the programs get full paths."""
    prefix, name = ("s=", word[2:]) if word.startswith("s=") else ("", word)
    if name.endswith((".dll", ".so")):
        return prefix + str(BIN / name)
    return word


def program(name):
    return str(BIN / (name + (".exe" if WINDOWS else "")))


_widths = {}
def widths():
    if not _widths:
        for line in subprocess.run([program("feed"), "widths"], capture_output=True, text=True, check=True).stdout.splitlines():
            name, bits = line.split()
            _widths[name] = int(bits)
        _widths.update({m: 64 for m in MIXERS})
    return _widths


_fingerprints = {}
def fingerprint(test):
    """A hash of what the engine gives today, so that old results are not mistaken for results of changed code."""
    if test.feed:
        key = tuple(test.feed[:2]) + (("1", "17", "1") if test.feed[0] in ("mixer", "pattern") else tuple(test.feed[2:]))
        feeds = [key]
    else:
        engine = next(w for w in test.command[1:] if not w.startswith("s=") and w.endswith((".dll", ".so"))).rsplit(".", 1)[0]
        feeds = [("sequence", engine, "1"), ("first", engine)]
    parts = []
    for feed in feeds:
        if feed not in _fingerprints:
            p = subprocess.Popen([program("feed"), *feed], stdout=subprocess.PIPE)
            data = p.stdout.read(65536)
            p.stdout.close()
            p.wait()
            _fingerprints[feed] = hashlib.sha256(data).hexdigest()[:16]
        parts.append(_fingerprints[feed])
    return "-".join(parts)


class Runner:
    def __init__(self, out):
        self.out, self.lock, self.running, self.stopping = out, threading.Lock(), set(), False

    def log(self, test):
        return self.out / f"{test.name}.txt"

    def result(self, test):
        """The verdict of a finished test that is still valid, or None."""
        path = self.log(test)
        if not path.exists():
            return None
        text = path.read_text(encoding="utf8", errors="replace")
        return verdict(test, text) if f"# output fingerprint: {fingerprint(test)}\n" in text else None

    def start(self, command, **options):
        with self.lock:
            if self.stopping:
                raise InterruptedError
            if WINDOWS:
                options["creationflags"] = subprocess.BELOW_NORMAL_PRIORITY_CLASS
            p = subprocess.Popen([program(command[0]), *map(full_path, command[1:])], **options)
            self.running.add(p)
            return p

    def stop(self):
        with self.lock:
            self.stopping = True
            for p in self.running:
                p.kill()

    def run(self, test):
        path = self.log(test)
        partial = path.with_suffix(".partial")
        path.parent.mkdir(parents=True, exist_ok=True)
        shown = " ".join(test.command)
        if test.feed:
            shown = "feed " + " ".join(test.feed) + " | " + shown
        feeder = None
        began = time.time()
        try:
            # TestU01 writes its report to the folder it runs in, so every test gets its own.
            with tempfile.TemporaryDirectory() as folder, open(partial, "wb") as f:
                f.write(f"# {shown}\n# output fingerprint: {fingerprint(test)}\n\n".encode())
                f.flush()
                if test.feed:
                    feeder = self.start(["feed", *test.feed], stdout=subprocess.PIPE)
                tester = self.start(test.command, stdin=feeder.stdout if feeder else subprocess.DEVNULL,
                                    stdout=f, stderr=subprocess.STDOUT, cwd=folder)
                if feeder:
                    feeder.stdout.close()  # so that the feeder notices when the tester stops reading
                tester.wait()
                report = pathlib.Path(folder) / "report.txt"
                if report.exists():
                    f.write(b"\n--- report.txt ---\n" + report.read_bytes())
        except InterruptedError:
            return None
        finally:
            if feeder:
                feeder.kill()
                feeder.wait()
            with self.lock:
                self.running = {p for p in self.running if p.poll() is None}
        if self.stopping:
            return None
        partial.write_bytes(partial.read_bytes().replace(b"\r\n", b"\n"))
        result = verdict(test, partial.read_text(encoding="utf8", errors="replace"))
        if result:
            partial.replace(path)
        if not test.name.startswith("rrc-") or not result:
            print(f"{time.strftime('%m-%d %H:%M')}  {judge(test, result):<11} {test.name}: "
                  f"{result[1] if result else f'did not finish, see {partial}'}  ({time.time() - began:.0f} s)", flush=True)
        return result

    def run_all(self, phases):
        for cores, tests in phases:
            todo = [t for t in tests if not self.result(t)]
            with concurrent.futures.ThreadPoolExecutor(max(1, CPUS // cores)) as pool:
                jobs = [pool.submit(self.run, t) for t in todo]
                try:
                    while not all(j.done() for j in jobs):
                        time.sleep(0.2)  # waiting for a job directly would not notice Ctrl+C on Windows
                except KeyboardInterrupt:
                    self.stop()
                    raise
                for j in jobs:
                    j.result()  # passes on any exception


def judge(test, result):
    if not result:
        return "UNFINISHED"
    if test.expect is None:
        return "measured"
    return "ok" if result[0] == (test.expect == "fail") else "UNEXPECTED"


def reruns(runner, tests):
    """BigCrush gives 160 results per engine, and 1 in 500 looks odd by pure chance. So every odd one runs
    again with two new seeds: a real flaw comes back, and bad luck doesn't."""
    again = []
    for test in tests:
        if test.name.startswith("bigcrush/") and runner.result(test):
            text = runner.log(test).read_text(encoding="utf8", errors="replace")
            odd = sorted({number for number, _, edge in p_values(text) if 1e-10 <= edge < 1e-3})
            engine = test.name.split("/")[1]
            again += [testu01("BigCrush", engine, None, number, seed) for number in odd for seed in (2, 3)]
    return again


def summarize(runner, tests):
    """Prints what matters and writes summary.md. True if everything went as expected."""
    rows, rrc, good = [], collections.defaultdict(list), True
    for test in tests:
        result = runner.result(test)
        good &= judge(test, result) in ("ok", "measured")
        if test.name.startswith("rrc-"):
            rrc[test.name.split("/")[0]].append((test, result))
        else:
            rows.append((judge(test, result), test.name, result[1] if result else "not run"))
    for name, all_ in rrc.items():
        done = [r for _, r in all_ if r]
        failed = [float(re.search(r"2\^([\d.]+)", r[1])[1]) for r in done if r[0]]
        what = f"{len(failed)} of {len(done)} patterns failed"
        if failed:
            what += f", at 2^{min(failed):g} to 2^{max(failed):g} bytes"
        verdicts = {judge(t, r) for t, r in all_}
        rows.append((next(v for v in ("UNFINISHED", "UNEXPECTED", "measured", "ok") if v in verdicts), name, what))
    runner.out.mkdir(parents=True, exist_ok=True)
    table = "| | Test | Result |\n|---|---|---|\n" + "".join(f"| {a} | {b} | {c} |\n" for a, b, c in rows)
    (runner.out / "summary.md").write_text(table, encoding="utf8", newline="\n")
    count = collections.Counter(r[0] for r in rows)
    print("\n" + ", ".join(f"{n} {what}" for what, n in count.items()) + f". See {runner.out / 'summary.md'}")
    for a, b, c in rows:
        if a in ("UNEXPECTED", "UNFINISHED"):
            print(f"  {a}  {b}: {c}")
    return good


# --- Building ------------------------------------------------------------------------------------

def find_cmake():
    found = shutil.which("cmake")
    if not found and WINDOWS:  # Visual Studio brings its own, but doesn't put it on the PATH
        vswhere = pathlib.Path(os.environ.get("ProgramFiles(x86)", "")) / "Microsoft Visual Studio/Installer/vswhere.exe"
        if vswhere.exists():
            lines = subprocess.run([str(vswhere), "-latest", "-products", "*", "-find", r"Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"],
                                   capture_output=True, text=True).stdout.split("\n")
            found = lines[0].strip()
    return found or sys.exit("CMake was not found. Install it, or add it to your PATH.")


def build():
    cmake, log = find_cmake(), BUILD / "build.txt"
    BUILD.mkdir(exist_ok=True)
    print("Building (the first time also downloads PractRand, SmokeRand and TestU01)...", flush=True)
    with open(log, "wb") as f:
        for command in ([cmake, "-S", str(HERE), "-B", str(BUILD)],
                        [cmake, "--build", str(BUILD), "--config", "Release", "--parallel", str(CPUS)]):
            if subprocess.run(command, stdout=f, stderr=subprocess.STDOUT).returncode:
                sys.exit(f"The build failed, see {log}")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("mode", choices=["quick", "full"])
    parser.add_argument("--only", default="", metavar="TEXT")
    parser.add_argument("--list", action="store_true")
    parser.add_argument("--status", action="store_true")
    args = parser.parse_args()

    build()
    runner = Runner(BUILD / "results" / args.mode)
    phases = quick_tests() if args.mode == "quick" else full_tests()
    phases = [(cores, [t for t in tests if args.only in t.name]) for cores, tests in phases]
    tests = [t for _, group in phases for t in group]
    if not tests:
        sys.exit(f"No test has {args.only!r} in its name")
    if args.list:
        print("\n".join(t.name for t in tests))
        return 0
    if not args.status:
        if args.mode == "quick" and runner.out.exists():
            shutil.rmtree(runner.out)
        if WINDOWS:  # don't go to sleep while the tests run
            import ctypes
            ctypes.windll.kernel32.SetThreadExecutionState(0x80000001)
        else:
            os.nice(10)
        try:
            runner.run_all(phases)
            runner.run_all([(1, reruns(runner, tests))])
        except KeyboardInterrupt:
            print("\nStopped." + (" Run it again to continue." if args.mode == "full" else ""))
            return 1
    return 0 if summarize(runner, tests + reruns(runner, tests)) else 1


if __name__ == "__main__":
    sys.exit(main())
