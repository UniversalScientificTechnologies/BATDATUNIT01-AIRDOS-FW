#
# Firmware version of AIRDOS: PlatformIO extra script (pre) and a command
# line tool for the CI (.github/workflows/).
#
# The version is  MAJOR.MINOR.RELEASE-<type>  with <type> one of
#
#   User      a build on a local PC (default)
#   CIBuild   the CI build of a push or a pull request
#   Beta<n>   a prerelease, <n> = BETA + 1 (the n-th beta of this release)
#   Release   a release
#
# RELEASE is the number of the *next* release: everything built after
# release 3.0.2 is 3.0.3-... until 3.0.3 is released.
#
# Everything comes from the file AIRDOS/version:
#
#   MAJOR 3          programmer
#   MINOR 0          programmer
#   RELEASE 2        CI: number of the next release
#   BETA 1           CI: betas of the next release so far
#   COUNTED_FOR 3.0  CI: MAJOR.MINOR the counters belong to
#
# When the programmer changes MAJOR or MINOR, COUNTED_FOR no longer matches
# and the counters start again: RELEASE 1, BETA 0. The build computes that
# itself (a local build right after the change already shows x.y.1), the
# CI writes it into the file.
#
# As the extra script it passes to the build
#
#   FW_VERSION   "3.0.2-User"
#   FW_BUILD     "User", "CIBuild", "Beta", "Release"   ($DOS <build_type>)
#   FW_GIT_HASH  "<sha>", "<sha>-dirty" or "nogit"
#
# The build type comes from the environment variable AIRDOS_BUILD_TYPE
# (set by the CI), "User" without it.
#
# <sha> is the last commit that changed the firmware, not HEAD: this
# project, the submodules xDOS-lib and xDOS-versions and the board
# definition. It ignores the build scripts, the tests, the version file
# (its numbers are in FW_VERSION) and the documentation (*.md) - a commit
# of those does not change the hash, so the hexes in build/ stay the same
# as a fresh build until the firmware itself changes. -dirty: built from
# uncommitted changes of those paths. Without git: "nogit".
#
# Command line (the CI; from any directory):
#
#   version.py version <type>   prints the version, e.g. 3.0.2-Beta2
#   version.py tag <type>       the git tag: AIRDOS-3.0.2-BETA2, AIRDOS-3.0.2
#   version.py next <type>      rewrites the file after a build of <type>:
#                               counters reset for a new MAJOR.MINOR,
#                               Beta: BETA + 1, Release: RELEASE + 1, BETA 0
#

import os
import re
import subprocess
import sys

TYPES = ["User", "CIBuild", "Beta", "Release"]

# Relative to the project directory (AIRDOS/).
FIRMWARE_PATHS = [".", "../xDOS-lib", "../xDOS-versions", "../boards"]
IGNORED_PATHS = ["scripts", "test", "version"]
IGNORED_GLOBS = ["**/*.md"]

FIELDS = ["MAJOR", "MINOR", "RELEASE", "BETA", "COUNTED_FOR"]
COMMENTS = {
    "MAJOR": "programmer",
    "MINOR": "programmer",
    "RELEASE": "CI: number of the next release",
    "BETA": "CI: betas of the next release so far",
    "COUNTED_FOR": "CI: MAJOR.MINOR the counters belong to",
}


def project_dir():
    return os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def version_file(project):
    return os.path.join(project, "version")


def read(project):
    """The fields of the version file; the counters already reset when
    MAJOR.MINOR changed."""
    v = {}
    with open(version_file(project)) as f:
        for line in f:
            line = line.split("#", 1)[0].split()
            if len(line) == 2 and line[0] in FIELDS:
                v[line[0]] = line[1]
    for k in FIELDS:
        if k not in v:
            raise ValueError("version: %s missing" % k)
    for k in ["MAJOR", "MINOR", "RELEASE", "BETA"]:
        if not re.fullmatch(r"\d+", v[k]):
            raise ValueError("version: %s is not a number" % k)
        v[k] = int(v[k])
    major_minor = "%d.%d" % (v["MAJOR"], v["MINOR"])
    if v["COUNTED_FOR"] != major_minor:
        v["RELEASE"] = 1
        v["BETA"] = 0
        v["COUNTED_FOR"] = major_minor
    return v


def write(project, v):
    with open(version_file(project), "w") as f:
        f.write("# Firmware version, see scripts/version.py\n")
        for k in FIELDS:
            f.write("%-12s %-5s # %s\n" % (k, v[k], COMMENTS[k]))


def check_type(build_type):
    if build_type not in TYPES:
        raise ValueError("build type %r, expected one of %s" % (build_type, ", ".join(TYPES)))


def version_string(v, build_type):
    check_type(build_type)
    suffix = build_type
    if build_type == "Beta":
        suffix = "Beta%d" % (v["BETA"] + 1)
    return "%d.%d.%d-%s" % (v["MAJOR"], v["MINOR"], v["RELEASE"], suffix)


def tag(v, build_type):
    base = "AIRDOS-%d.%d.%d" % (v["MAJOR"], v["MINOR"], v["RELEASE"])
    if build_type == "Beta":
        return "%s-BETA%d" % (base, v["BETA"] + 1)
    if build_type == "Release":
        return base
    raise ValueError("only Beta and Release are tagged")


def after_build(v, build_type):
    check_type(build_type)
    v = dict(v)
    if build_type == "Beta":
        v["BETA"] += 1
    elif build_type == "Release":
        v["RELEASE"] += 1
        v["BETA"] = 0
    return v


def _git(project, *args):
    return subprocess.check_output(
        ["git"] + list(args), cwd=project, stderr=subprocess.DEVNULL
    ).decode().strip()


def git_hash(project):
    """"<sha>", "<sha>-dirty", or "nogit"."""
    try:
        pathspec = (FIRMWARE_PATHS + [":(exclude)" + p for p in IGNORED_PATHS]
                    + [":(exclude,glob)" + g for g in IGNORED_GLOBS])
        sha = _git(project, "log", "-1", "--format=%H", "--", *pathspec)
        if not sha:
            return "nogit"
        status = _git(project, "status", "--porcelain", "--untracked-files=normal",
                      "--", *pathspec)
    except (OSError, subprocess.CalledProcessError):
        return "nogit"
    return sha + ("-dirty" if status else "")


def main(argv):
    if len(argv) != 3 or argv[1] not in ["version", "tag", "next"]:
        sys.stderr.write("usage: version.py version|tag|next <%s>\n" % "|".join(TYPES))
        return 2
    project = project_dir()
    v = read(project)
    if argv[1] == "version":
        print(version_string(v, argv[2]))
    elif argv[1] == "tag":
        print(tag(v, argv[2]))
    else:
        write(project, after_build(v, argv[2]))
    return 0


try:
    Import("env")  # noqa: F821 - provided by PlatformIO/SCons
except NameError:  # run from the command line
    env = None

if env is not None:
    _project = env.subst("$PROJECT_DIR")
    _type = os.environ.get("AIRDOS_BUILD_TYPE", "User")
    _v = read(_project)
    _version = version_string(_v, _type)
    _hash = git_hash(_project)
    print("version.py: %s, %s" % (_version, _hash))
    env.Append(CPPDEFINES=[
        ("FW_VERSION", env.StringifyMacro(_version)),
        ("FW_BUILD", env.StringifyMacro(_type)),
        ("FW_GIT_HASH", env.StringifyMacro(_hash)),
    ])
elif __name__ == "__main__":
    sys.exit(main(sys.argv))
