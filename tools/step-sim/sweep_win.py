"""参数敏感性扫描：不同 STEP_WIN_LEN 下各步态场景的计数准确性。
生成临时变体到 /tmp（不改动工程源文件），逐个编译运行。"""
import os, re, subprocess, shutil

SRC = os.path.dirname(os.path.abspath(__file__))
TMP = "/tmp/step_sweep"
shutil.rmtree(TMP, ignore_errors=True)
os.makedirs(TMP)

hdr = open(os.path.join(SRC, "bsp_step.h"), encoding="utf-8").read()
src = open(os.path.join(SRC, "bsp_step.c"), encoding="utf-8").read()
test = open(os.path.join(SRC, "test_step.c"), encoding="utf-8").read()
shim = open(os.path.join(SRC, "stm32f10x.h"), encoding="utf-8").read()

print("WIN_LEN | idle | micro | normal50 | slow30 | fast60 | too-fast100")
print("--------+------+-------+----------+--------+--------+------------")
for W in (50, 60, 75, 90, 100):
    d = os.path.join(TMP, f"w{W}")
    os.makedirs(d)
    h2 = re.sub(r"(#define STEP_WIN_LEN\s+)\d+", rf"\g<1>{W}", hdr)
    for name, data in (("bsp_step.h", h2), ("bsp_step.c", src),
                       ("test_step.c", test), ("stm32f10x.h", shim)):
        open(os.path.join(d, name), "w", encoding="utf-8").write(data)
    subprocess.run(["gcc", "-O2", "-o", "t", "test_step.c", "bsp_step.c"],
                   cwd=d, check=True)
    out = subprocess.run(["./t"], cwd=d, capture_output=True, text=True).stdout
    got = [int(m) for m in re.findall(r"got=(\d+)", out)]
    # 顺序: idle, micro, normal, slow, fast, too-fast
    print(f"{W:7d} | {got[0]:4d} | {got[1]:5d} | {got[2]:8d} | {got[3]:6d} | {got[4]:6d} | {got[5]:11d}")
