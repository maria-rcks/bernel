# The programs that must print the same on bernel and on Linux, and how to run them. For test/programs.sh and
# tools/expect.sh.
SAME="hello groups memory files paths copies mounts locks notify unix inet netlink process threads maps terminal events honest proc-test users limits clone pidfd sched timers select holes edges harm diag formats truth shell first"
# What they print, without the kernel's own lines.
clean() { tr -d '\r' < "$1" | grep -avE '^\[[0-9 .]+(ms)?\]|^  (0x|free)|^bernel$|^$' || true; }
line_of() { case $1 in shell) echo "$2bin/sh -- /script.sh a b";; first) echo "$2first.sh -- a b";; *) echo "$2$1";; esac; }
run_bernel() { CPUS=2 MEM=1G timeout 50 tools/run.sh settle $(line_of "$1" init=/); }
run_linux() { CPUS=2 MEM=1G timeout 50 tools/linux.sh $(line_of "$1" ""); }
