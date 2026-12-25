"""Build in a clean CI checkout and test the installed SDK."""
import os
from pathlib import Path
import secrets
import shutil
import subprocess as sp
import sys
import time

if os.environ.get("GITHUB_ACTIONS") != "true":
    sys.exit("Run this build on an isolated GitHub runner using scripts/test-all.sh.")
win = sys.platform == "win32"
root = Path.cwd()
out = root / "results"
out.mkdir(exist_ok=True)
work = Path("C:/tb") if win else root / "build"
sdk = work / "sdk"
gen = ["-G", "Visual Studio 17 2022", "-A", "x64"] if win else []
env = os.environ.copy()


def run(*args, **kw):
    print("+", *args)
    sp.run(args, check=True, env=env, **kw)


def windows_mysql(executables):
    # A separate, loopback-only instance avoids using the runner's MySQL account.
    servers = list(Path("C:/Program Files/MySQL").glob("MySQL Server */bin/mysqld.exe"))
    server = servers[-1] if servers else Path(shutil.which("mysqld.exe") or "mysqld.exe")
    client = server.with_name("mysql.exe")
    data = work / "db"
    opts = [server, "--no-defaults", f"--datadir={data}", "--console"]
    run(*opts, "--initialize-insecure")
    # mysqld on Windows can spawn a monitor process. Keep both processes
    # off the CI output pipe and shut down the server over its private port.
    connection = ["--no-defaults", "--protocol=tcp", "-h127.0.0.1", "-P33307", "-uroot"]
    with (work / "mysqld.log").open("wb") as log:
        proc = sp.Popen([*opts, "--bind-address=127.0.0.1", "--port=33307", "--mysqlx=OFF"],
                        stdin=sp.DEVNULL, stdout=log, stderr=sp.STDOUT)
    try:
        cli = [client, *connection]
        for _ in range(60):
            if proc.poll() is not None:
                raise RuntimeError("MySQL stopped before accepting connections")
            if sp.run([*cli, "-e", "SELECT 1"], stderr=sp.DEVNULL).returncode == 0:
                break
            time.sleep(1)
        else:
            raise TimeoutError("MySQL did not start")
        password = secrets.token_hex(24)
        sp.run(cli, input=f"CREATE USER 'sdkcheck'@'%' IDENTIFIED BY '{password}' REQUIRE SSL;",
               text=True, check=True)
        env["TARS_TEST_PASSWORD"] = password
        for label, exe in executables:
            run(exe, "--gtest_filter=NativeMySQL.query", f"--gtest_output=xml:{out}/{label}-query.xml")
    finally:
        if proc.poll() is None:
            try:
                run(server.with_name("mysqladmin.exe"), *connection, "shutdown", timeout=45)
                proc.wait(timeout=30)
            finally:
                if proc.poll() is None:
                    sp.run(["taskkill", "/PID", str(proc.pid), "/T", "/F"], timeout=15)
        print("MySQL process exited", proc.returncode)


if win:
    run("perl", "-e", 'die "Native Perl required" unless $^O eq "MSWin32"')
    env["CL"] = "/MP4"
    env["PATH"] = os.pathsep.join([str(sdk / p) for p in ("lib", "thirdparty/bin")] + [env["PATH"]])
run("cmake", "--version")
run("cmake", "-S", ".", "-B", work, *gen, f"-DINSTALL_PREFIX={sdk.as_posix()}",
    "-DTARS_MYSQL=ON", "-DTARS_SSL=ON", "-DONLY_LIB=ON", "-DCMAKE_BUILD_TYPE=Release",
    "-DENABLE_SHARED=" + ("ON" if win else "OFF"))
run("cmake", "--build", work, "--config", "Release", "--parallel", "3")
# The protocol submodule also installs into an absolute path outside the SDK.
# Stage all Unix destinations without writing to /home or the user's home.
if not win:
    env["DESTDIR"] = str(work / "staging")
run("cmake", "--install", work, "--config", "Release")
if not win:
    sdk = Path(env.pop("DESTDIR")) / sdk.relative_to(sdk.anchor)
checks = []
for label in (["static", "shared"] if win else ["static"]):
    build = work / label
    run("cmake", "-S", "scripts/mysql-sdk", "-B", build, *gen, f"-DSDK={sdk.as_posix()}",
        "-DCMAKE_BUILD_TYPE=Release", "-DENABLE_SHARED=" + ("ON" if label == "shared" else "OFF"))
    run("cmake", "--build", build, "--config", "Release")
    exe = next((build / "bin").rglob("MySQLCheck.exe" if win else "MySQLCheck"))
    run(exe, "--gtest_filter=UtilMysqlTest.clientVersion", f"--gtest_output=xml:{out}/{label}.xml")
    checks.append((label, exe))
if win:
    windows_mysql(checks)
shutil.make_archive(str(out / "sdk"), "zip", sdk)
