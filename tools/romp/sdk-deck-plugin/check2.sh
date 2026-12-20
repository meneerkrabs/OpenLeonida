#!/opt/homebrew/bin/bash
cd "$(dirname "$0")" || exit 99
MAIN=$(pwd); mkdir -p verify
( cd pass2 && ./check.sh ) > verify/check_pass2.log 2>&1
awk '/^-- nm:/{s=1} /^-- defined T count/{s=0} /^== window ascii ==/{s=1} /^== mutation check ==/{s=0} !s' verify/check_pass2.log | cut -c1-230
python3 pass2/accept2.py "$MAIN/verify/check_pass2.log" "$MAIN/baseline_mut.json" "$MAIN/pass2/verify/mut.json"; rc=$?
if [ $rc -eq 0 ]; then
  echo "== promoting pass 2 into the main tree (pass-1 files kept in pass1-final/) =="
  mkdir -p pass1-final
  for p in src include tests tools build_host.sh build_ps5.sh README.md; do cp -R "$p" pass1-final/; rm -rf "./$p"; cp -R "pass2/$p" "./$p"; done
  [ -d build ] && mv build "build.pass1.$(date +%s)"
  ./build_host.sh > verify/host_main.log 2>&1; echo "main build_host rc=$?"; grep -E 'HOST TESTS OK|SANITIZER' verify/host_main.log | tr '\n' '|'; echo
  ./build_ps5.sh > verify/ps5_main.log 2>&1; echo "main build_ps5 rc=$?"; grep -E 'PS5 object bytes|SYMBOL CHECK|T vise_plugin' verify/ps5_main.log | tr '\n' '|'; echo
else
  echo "== pass 2 REJECTED: main tree stays at pass 1 =="
fi
exit $rc
