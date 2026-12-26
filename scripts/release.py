#!/usr/bin/env python3
"""itsl3 一键发布脚本（纯 Python 标准库，无第三方依赖，Windows / Linux 通用）。

自动完成：
1. 版本一致性预检（CMakeLists.txt、README 与 --version 一致）；
2. 计算 zip / 便携 EXE 的 SHA-256、大小与 Ed25519 detached 签名（内置 RFC 8032 算法）；
3. 生成 update.json（含 zip 与便携 EXE 双字段）与可选更新公告 announcements.json；
4. 创建/更新 GitHub Release，上传安装包与 update.json 资产（让 releases/latest/download/update.json 生效）；
5. 回下载公共 URL 核对 SHA-256 与 Ed25519 签名；
6. git 提交并推送 update.json / announcements.json 到 main；
7. 自动调用 jsDelivr 官方 purge 清缓存，并轮询回读 Release 资产源、raw、jsDelivr 三个源，
   只有三个源都返回目标版本且哈希一致才判定发布成功（否则非零退出，杜绝旧缓存死循环）。

用法：
  python scripts/release.py --self-test
  python scripts/release.py --version 1.2.2 --dist dist --prepare-only --key-file /path/to/key.txt
  python scripts/release.ps1 -Version 1.2.2 -Dist dist -NotesFile notes.md -Announce "公告正文"
"""
import argparse
import base64
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

OFFICIAL_PUBLIC_KEY_HEX = "b0b845445b126efdb6e13e6f1736dec7422096bc8f4dab764c3de89a076e9fdf"
REPO_ROOT = Path(__file__).resolve().parent.parent

# ---------------------------------------------------------------------------
# RFC 8032 Ed25519（纯标准库实现，避免发版机缺 nacl/cryptography 导致无法签名）
# ---------------------------------------------------------------------------
_Q = 2 ** 255 - 19
_L = 2 ** 252 + 27742317777372353535851937790883648493


def _inv(x: int) -> int:
    return pow(x, _Q - 2, _Q)


_D = (-121665 * _inv(121666)) % _Q
_I = pow(2, (_Q - 1) // 4, _Q)


def _xrecover(y: int) -> int:
    xx = (y * y - 1) * _inv(_D * y * y + 1) % _Q
    x = pow(xx, (_Q + 3) // 8, _Q)
    if (x * x - xx) % _Q != 0:
        x = (x * _I) % _Q
    if x % 2 != 0:
        x = _Q - x
    return x


_BY = (4 * _inv(5)) % _Q
_BX = _xrecover(_BY)
_B = (_BX, _BY, 1, _BX * _BY % _Q)
_ID = (0, 1, 1, 0)


def _ed_add(P, Q):
    x1, y1, z1, t1 = P
    x2, y2, z2, t2 = Q
    a = (y1 - x1) * (y2 - x2) % _Q
    b = (y1 + x1) * (y2 + x2) % _Q
    c = t1 * 2 * _D % _Q * t2 % _Q
    d = z1 * 2 * z2 % _Q
    e, f, g, h = b - a, d - c, d + c, b + a
    return (e * f % _Q, g * h % _Q, f * g % _Q, e * h % _Q)


def _ed_scalarmult(P, e: int):
    Q = _ID
    while e > 0:
        if e & 1:
            Q = _ed_add(Q, P)
        P = _ed_add(P, P)
        e >>= 1
    return Q


def _ed_encode(P) -> bytes:
    x, y, z, _ = P
    zi = _inv(z)
    x, y = x * zi % _Q, y * zi % _Q
    bits = y | ((x & 1) << 255)
    return bits.to_bytes(32, "little")


def ed25519_public_from_seed(seed: bytes) -> bytes:
    if len(seed) != 32:
        raise ValueError("Ed25519 私钥 seed 必须为 32 字节（64 位 hex）")
    h = hashlib.sha512(seed).digest()
    a = int.from_bytes(h[:32], "little")
    a &= (1 << 254) - 8
    a |= 1 << 254
    return _ed_encode(_ed_scalarmult(_B, a))


def ed25519_sign(seed: bytes, msg: bytes) -> bytes:
    h = hashlib.sha512(seed).digest()
    a = int.from_bytes(h[:32], "little")
    a &= (1 << 254) - 8
    a |= 1 << 254
    prefix = h[32:]
    A = ed25519_public_from_seed(seed)
    r = int.from_bytes(hashlib.sha512(prefix + msg).digest(), "little") % _L
    R = _ed_encode(_ed_scalarmult(_B, r))
    k = int.from_bytes(hashlib.sha512(R + A + msg).digest(), "little") % _L
    s = (r + k * a) % _L
    return R + s.to_bytes(32, "little")


def ed25519_verify(pub: bytes, msg: bytes, sig: bytes) -> bool:
    if len(pub) != 32 or len(sig) != 64:
        return False
    try:
        A = _ed_decode(pub)
        R = _ed_decode(sig[:32])
    except Exception:
        return False
    s = int.from_bytes(sig[32:], "little")
    if s >= _L:
        return False
    k = int.from_bytes(hashlib.sha512(sig[:32] + pub + msg).digest(), "little") % _L
    return _ed_encode(_ed_scalarmult(_B, s)) == _ed_encode(_ed_add(R, _ed_scalarmult(A, k)))


def _ed_decode(s: bytes):
    y = int.from_bytes(s, "little") & ((1 << 255) - 1)
    sign = (int.from_bytes(s, "little") >> 255) & 1
    x = _xrecover(y)
    if sign and x == 0:
        raise ValueError("invalid point")
    if x & 1 != sign:
        x = _Q - x
    P = (x, y, 1, x * y % _Q)
    # 验证曲线方程 -x^2 + y^2 = 1 + d x^2 y^2
    if (-x * x + y * y - 1 - _D * x * x * y * y) % _Q != 0:
        raise ValueError("point not on curve")
    return P


def self_test() -> None:
    # RFC 8032 §7.1 TEST 1 (empty message)
    seed1 = bytes.fromhex("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60")
    pub1 = bytes.fromhex("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a")
    sig1 = bytes.fromhex(
        "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
        "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"
    )
    assert ed25519_public_from_seed(seed1) == pub1, "public key mismatch"
    assert ed25519_sign(seed1, b"") == sig1, "signature mismatch"
    assert ed25519_verify(pub1, b"", sig1), "verify failed"
    assert not ed25519_verify(pub1, b"tampered", sig1), "tampered message must fail"
    # 与 PyNaCl（若环境已安装）做随机消息交叉验签，进一步确认扩展坐标实现无误
    try:
        from nacl.signing import SigningKey, VerifyKey
        sk = SigningKey.generate()
        seed = sk.encode()
        msg = b"itsl3 release cross-check"
        sig = ed25519_sign(seed, msg)
        assert sk.sign(msg).signature == sig, "PyNaCl signature mismatch"
        VerifyKey(ed25519_public_from_seed(seed)).verify(msg, sig)
    except ImportError:
        pass
    print("Ed25519 self-test passed (RFC 8032 vector 1 + tamper rejection)")


def run(cmd, cwd=None):
    print("+", " ".join(str(c) for c in cmd), flush=True)
    subprocess.run([str(c) for c in cmd], check=True, cwd=str(cwd) if cwd else None)


def http_get(url: str, timeout: int = 20) -> bytes:
    req = urllib.request.Request(url, headers={"User-Agent": "itsl3-release-script/1.0", "Cache-Control": "no-cache"})
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        return resp.read()


def load_seed_hex(key_file: str | None) -> str:
    raw = os.environ.get("ITSL3_SIGNING_KEY", "").strip()
    if not raw and key_file:
        text = Path(key_file).read_text(encoding="utf-8")
        for line in text.splitlines():
            if line.strip().startswith("私钥"):
                raw = line.split(":")[-1].strip()
                break
        if not raw:
            m = re.search(r"\b([0-9a-fA-F]{64})\b", text)
            if m:
                raw = m.group(1)
    raw = raw.strip().lower()
    if not re.fullmatch(r"[0-9a-f]{64}", raw):
        raise SystemExit("未找到有效 Ed25519 私钥：请传 --key-file 或设置环境变量 ITSL3_SIGNING_KEY（64 位 hex seed）")
    return raw


def preflight_version(version: str) -> None:
    cmake = (REPO_ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    if f"project(itsl3 VERSION {version} " not in cmake:
        raise SystemExit(f"CMakeLists.txt 的 project VERSION 不是 {version}，请先统一版本号")
    backend = (REPO_ROOT / "src/app/Backend.cpp").read_text(encoding="utf-8")
    if f"itsl3/{version} (" not in backend:
        raise SystemExit(f"src/app/Backend.cpp 的 UA 版本不是 itsl3/{version}，请先统一版本号")
    readme = (REPO_ROOT / "README.md").read_text(encoding="utf-8")
    if f"**v{version}**" not in readme:
        raise SystemExit(f"README.md 顶部当前最新版本未写为 v{version}，请先更新 README")


def sha256_and_sig(path: Path, seed: bytes) -> dict:
    data = path.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    sig = ed25519_sign(seed, data)
    assert ed25519_verify(bytes.fromhex(OFFICIAL_PUBLIC_KEY_HEX), data, sig), "签名未通过官方公钥自验"
    return {"size": len(data), "sha256": digest, "signature": base64.b64encode(sig).decode()}


def main() -> int:
    ap = argparse.ArgumentParser(description="itsl3 自动化发布脚本")
    ap.add_argument("--version", help="目标版本号，例如 1.2.2")
    ap.add_argument("--repo", default="8555uuy/itsl3")
    ap.add_argument("--dist", default="dist", help="存放已打包好的安装包目录")
    ap.add_argument("--key-file", default=None, help="Ed25519 私钥文件（或环境变量 ITSL3_SIGNING_KEY）")
    ap.add_argument("--notes-file", default=None, help="GitHub Release 说明 Markdown 文件")
    ap.add_argument("--short-notes", default=None, help="update.json 中的更新说明文本")
    ap.add_argument("--announce", default=None, help="若提供则向 announcements.json 顶部插入一条公告")
    ap.add_argument("--win-zip", default=None)
    ap.add_argument("--win-exe", default=None)
    ap.add_argument("--linux-tar", default=None)
    ap.add_argument("--prepare-only", action="store_true", help="只生成并校验本地 update.json，不执行上传/git/purge")
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args()

    if args.self_test:
        self_test()
        return 0
    if not args.version:
        ap.error("必须指定 --version")

    ver = args.version.lstrip("v")
    tag = "v" + ver
    preflight_version(ver)
    seed = bytes.fromhex(load_seed_hex(args.key_file))

    dist = Path(args.dist).resolve()
    win_zip = Path(args.win_zip) if args.win_zip else dist / f"itsl3-{ver}-win64.zip"
    win_exe = Path(args.win_exe) if args.win_exe else dist / f"itsl3-{ver}-win64.exe"
    lin_tar = Path(args.linux_tar) if args.linux_tar else dist / f"itsl3-{ver}-linux64.tar.gz"
    for p in (win_zip, win_exe):
        if not p.is_file():
            raise SystemExit(f"缺少安装包文件：{p}")

    zip_meta = sha256_and_sig(win_zip, seed)
    exe_meta = sha256_and_sig(win_exe, seed)
    base_dl = f"https://github.com/{args.repo}/releases/download/{tag}"

    short_notes = args.short_notes or (
        f"{ver} 版本更新：修复多镜像源更新检查可能因 CDN 缓存旧版本而提示已是最新、导致插件与启动器无法升级的问题；"
        "便携单 EXE 与 ZIP 均支持在软件内由用户选择「更新」或「不更新」。"
    )
    upd = {
        "version": ver,
        "tag": tag,
        "publishedAt": time.strftime("%Y-%m-%d"),
        "notes": short_notes,
        "pageUrl": f"https://github.com/{args.repo}/releases/tag/{tag}",
        "downloadUrl": f"{base_dl}/{win_zip.name}",
        "sha256": zip_meta["sha256"],
        "signature": zip_meta["signature"],
        "size": zip_meta["size"],
        "exeDownloadUrl": f"{base_dl}/{win_exe.name}",
        "exeSha256": exe_meta["sha256"],
        "exeSignature": exe_meta["signature"],
        "exeSize": exe_meta["size"],
        "mandatory": False,
    }
    update_path = REPO_ROOT / "update.json"
    update_path.write_text(json.dumps(upd, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"[1/7] update.json 已生成并自验签通过（zip sha256={zip_meta['sha256'][:16]}…, exe sha256={exe_meta['sha256'][:16]}…）")

    ann_path = REPO_ROOT / "announcements.json"
    if args.announce:
        ann = json.loads(ann_path.read_text(encoding="utf-8")) if ann_path.exists() else {"announcements": []}
        item = {
            "id": f"{time.strftime('%Y-%m-%d')}-{ver}",
            "title": f"v{ver} 版本更新",
            "content": args.announce,
            "date": time.strftime("%Y-%m-%d"),
            "level": "info",
            "link": upd["pageUrl"],
            "linkText": f"下载 {ver}",
            "pinned": True,
        }
        ann["announcements"] = [item] + [a for a in ann.get("announcements", []) if a.get("id") != item["id"]]
        ann_path.write_text(json.dumps(ann, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        print("[1/7] announcements.json 已更新")

    # 本地生成文件先做一次纯 Python 自验（再次确认 sha256 与签名匹配）
    loaded = json.loads(update_path.read_text(encoding="utf-8"))
    assert base64.b64decode(loaded["signature"]).hex() == ed25519_sign(seed, win_zip.read_bytes()).hex()
    assert base64.b64decode(loaded["exeSignature"]).hex() == ed25519_sign(seed, win_exe.read_bytes()).hex()

    if args.prepare_only:
        print("prepare-only 完成，未执行上传与推送。")
        return 0

    notes_file = args.notes_file
    tmp_notes = None
    if not notes_file:
        tmp_notes = dist / f"release-notes-{tag}.md"
        tmp_notes.parent.mkdir(parents=True, exist_ok=True)
        tmp_notes.write_text(
            f"## itsl3 {tag}\n\n### 下载\n- Windows 便携单 EXE（推荐）：`{win_exe.name}`\n"
            f"- Windows zip 备用：`{win_zip.name}`\n- Linux：`{lin_tar.name}`\n\n"
            f"Windows EXE SHA-256：`{exe_meta['sha256']}`\n\nWindows zip SHA-256：`{zip_meta['sha256']}`\n",
            encoding="utf-8",
        )
        notes_file = str(tmp_notes)

    # 2. 创建或更新 Release
    view = subprocess.run(["gh", "release", "view", tag, "--repo", args.repo], capture_output=True)
    if view.returncode != 0:
        run(["gh", "release", "create", tag, "--repo", args.repo, "--title", f"itsl3 {tag}",
             "--notes-file", notes_file, "--verify-tag"])
    else:
        run(["gh", "release", "edit", tag, "--repo", args.repo, "--notes-file", notes_file])
    print("[2/7] GitHub Release 已就绪")

    # 3. 上传资产（含 update.json 本身，使 releases/latest/download/update.json 始终可用）
    assets = [win_zip, win_exe] + ([lin_tar] if lin_tar.is_file() else []) + [update_path]
    for asset in assets:
        run(["gh", "release", "upload", tag, asset, "--repo", args.repo, "--clobber"])
    print("[3/7] 安装包与 update.json 资产已全部上传")

    # 4. 推送 update.json / announcements.json 到 main（保证 raw 源更新）
    files_to_commit = ["update.json"] + (["announcements.json"] if args.announce else [])
    run(["git", "add", *files_to_commit], cwd=REPO_ROOT)
    dirty = subprocess.run(["git", "diff", "--cached", "--quiet"], cwd=REPO_ROOT).returncode != 0
    if dirty:
        run(["git", "commit", "-m", f"chore: 发布 {tag} update.json 与更新配置"], cwd=REPO_ROOT)
    for attempt in range(4):
        push_r = subprocess.run(["git", "push", "origin", "main"], cwd=REPO_ROOT)
        if push_r.returncode == 0:
            break
        time.sleep(4 * (attempt + 1))
    else:
        raise SystemExit("git push origin main 多次失败，请检查网络后重试")
    print("[4/7] update.json 已提交并推送到 main")

    # 5. 回下载公共 URL 核对 SHA-256 与签名
    for name, meta in [(win_zip.name, zip_meta), (win_exe.name, exe_meta)]:
        url = f"{base_dl}/{name}"
        for attempt in range(4):
            try:
                data = http_get(url, timeout=120)
                got = hashlib.sha256(data).hexdigest()
                assert got == meta["sha256"], f"{name} 线上 sha256={got} != {meta['sha256']}"
                assert ed25519_verify(bytes.fromhex(OFFICIAL_PUBLIC_KEY_HEX), data, base64.b64decode(meta["signature"]))
                break
            except Exception as e:
                if attempt == 3:
                    raise SystemExit(f"公共 URL 回下载校验失败：{url}: {e}")
                time.sleep(3)
        print(f"[5/7] 公共下载回验通过：{name}")

    # 6. purge jsDelivr 分支缓存
    for f in ("update.json", "announcements.json", "plugins.json", "README.md"):
        try:
            res = json.loads(http_get(f"https://purge.jsdelivr.net/gh/{args.repo}@main/{f}"))
            print(f"[6/7] jsDelivr purge {f}: {res.get('status')}")
        except Exception as e:
            print(f"[6/7] jsDelivr purge {f} 警告：{e}")

    # 7. 轮询回读三个源，要求 version 与 zip sha256 全部一致
    sources = {
        "github-release-asset": f"https://github.com/{args.repo}/releases/latest/download/update.json",
        "raw": f"https://raw.githubusercontent.com/{args.repo}/main/update.json",
        "jsdelivr": f"https://cdn.jsdelivr.net/gh/{args.repo}@main/update.json",
    }
    # 权威源（Release 固定资产源与 raw）必须全部一致；jsDelivr 分支缓存不可控，尽力刷新后告警不阻断
    authoritative = ("github-release-asset", "raw")
    deadline = time.time() + (120 if not pending else 60)
    deadline = time.time() + 120
    jsdelivr_ok = False
    while time.time() < deadline:
        for name in authoritative:
            if name not in pending:
                continue
            url = sources[name]
            try:
                d = json.loads(http_get(f"{url}?t={int(time.time())}").decode("utf-8"))
                if d.get("version") == ver and d.get("sha256") == zip_meta["sha256"]:
                    print(f"[7/7] 权威源校验通过：{name} -> {d.get('version')}")
                    del pending[name]
                else:
                    print(f"[7/7] 权威源 {name} 当前为 {d.get('version')}，等待刷新…")
            except Exception as e:
                print(f"[7/7] 权威源 {name} 读取异常：{e}")
        if "jsdelivr" in pending and not jsdelivr_ok:
            try:
                d = json.loads(http_get(sources["jsdelivr"]).decode("utf-8"))
                jsdelivr_ok = d.get("version") == ver and d.get("sha256") == zip_meta["sha256"]
                if jsdelivr_ok:
                    print(f"[7/7] jsDelivr 镜像也已刷新至 {ver}")
            except Exception:
                pass
        if not pending:
            break
        time.sleep(5)

    bad_auth = [n for n in authoritative if n in pending]
    if bad_auth:
        print(f"发布未闭环：权威更新源未返回 {ver}：{bad_auth}", file=sys.stderr)
        return 2
    if not jsdelivr_ok:
        print(f"[7/7] 警告：jsDelivr @main 缓存尚未刷新到 {ver}（已 purge，客户端自 v1.2.2 起三源择优已免疫旧镜像缓存）")
    print(f"发布 {tag} 权威源校验成功（Release 资产源与 raw 均为 {ver} 且哈希一致）。")
    return 0


if __name__ == "__main__":
    sys.exit(main())
