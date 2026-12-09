"""扫描 WIN_LEN=60 下 MIN_PEAK / HYST 组合，寻找更优参数。
不改动工程源文件，只在临时目录生成变体编译运行。
判定：静止/微振动必须为 0；常速/慢走/快走越接近期望越好。"""
import os, re, subprocess, tempfile, itertools, shutil

SRC = os.path.dirname(os.path.abspath(__file__))
TMP = os.path.join(tempfile.gettempdir(), "step_sweep_peak")
shutil.rmtree(TMP, ignore_errors=True)
os.makedirs(TMP)

hdr  = open(os.path.join(SRC, "bsp_step.h"),   encoding="utf-8").read()
src  = open(os.path.join(SRC, "bsp_step.c"),   encoding="utf-8").read()
test = open(os.path.join(SRC, "test_step.c"),  encoding="utf-8").read()
shim = open(os.path.join(SRC, "stm32f10x.h"),  encoding="utf-8").read()

def patch(text, name, value):
    return re.sub(r"(#define\s+" + name + r"\s+)\d+", rf"\g<1>{value}", text)

EXPECT = (0, 0, 50, 30, 60, 50)
rows = []
for peak, hyst in itertools.product((400, 600, 800, 1000, 1200),
                                    (600, 800, 1000, 1200, 1500)):
    d = os.path.join(TMP, f"p{peak}h{hyst}")
    os.makedirs(d)
    h2 = patch(hdr, "STEP_WIN_LEN", 60)
    h2 = patch(h2, "STEP_MIN_PEAK", peak)
    h2 = patch(h2, "STEP_HYST", hyst)
    for name, data in (("bsp_step.h", h2), ("bsp_step.c", src),
                       ("test_step.c", test), ("stm32f10x.h", shim)):
        with open(os.path.join(d, name), "w", encoding="utf-8") as f:
            f.write(data)
    subprocess.run(["gcc", "-O2", "-o", "t", "test_step.c", "bsp_step.c"],
                   cwd=d, check=True)
    out = subprocess.run(["./t"], cwd=d, capture_output=True, text=True).stdout
    got = tuple(int(m) for m in re.findall(r"got=(\d+)", out))
    ok_noise = (got[0] == 0 and got[1] == 0)
    score = sum(abs(g - e) for g, e in zip(got, EXPECT))
    rows.append((peak, hyst, got, ok_noise, score))

print("PEAK HYST | idle micro norm slow fast lim | noise score")
for peak, hyst, got, ok, score in rows:
    flag = "OK " if ok else "BAD"
    print(f"{peak:4d} {hyst:4d} | {got[0]:4d} {got[1]:5d} {got[2]:4d} {got[3]:4d} {got[4]:4d} {got[5]:4d} | {flag} {score:3d}")

print("\n--- 静止/微振动为 0，按总误差排序 TOP 10 ---")
best = sorted([r for r in rows if r[3]], key=lambda r: r[4])[:10]
for peak, hyst, got, ok, score in best:
    print(f"PEAK={peak:4d} HYST={hyst:4d} score={score:2d}  got={got}")
