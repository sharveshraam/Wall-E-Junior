"""
Generate the known-image diagnostic fixture for the ESP32 firmware from the
EXPORTED INT8 model and a held-out test image, using the DESKTOP pipeline
(PIL bilinear resize -> (x/127.5)-1 -> int8 quantize -> INT8 TFLite).

Outputs:
  ESP32_FIRMWARE/model/known_image_input.h
      - wej_known_image_input[]       exact quantized input (int8, 96*96*3)
      - wej_known_image_expected_probs[]  desktop INT8 output probabilities
      - wej_known_image_name[]        source image identifier
  ESP32_FIRMWARE/tests/fixtures/known_image.rgb
      - raw RGB888 pixels of the source image (full resolution)
  ESP32_FIRMWARE/tests/fixtures/expected_input_int8.bin
      - expected quantized input for the C++ preprocessing parity test

Also VERIFIES (printing the result):
  - input/output quantization params of the tflite == required values
    (input scale 0.0078431377 zp -1; output scale 0.00390625 zp -128)
  - model_data.cc C array bytes == wall_e_junior_int8.tflite (sha256)

Usage (from repo root, after export_model.py):
  .venv/bin/python AI_TRAINING/tools/make_known_image_fixture.py \
      --model AI_TRAINING/models/wall_e_junior_int8.tflite \
      --image AI_TRAINING/dataset/processed/test/<class>/<file>
"""
from __future__ import annotations

import argparse
import hashlib
import re
import sys
from pathlib import Path

import numpy as np
from PIL import Image

REPO_ROOT = Path(__file__).resolve().parents[2]
MODEL_DIR = REPO_ROOT / "ESP32_FIRMWARE" / "model"
FIXTURE_DIR = REPO_ROOT / "ESP32_FIRMWARE" / "tests" / "fixtures"

REQ_IN_SCALE = 0.0078431377
REQ_IN_ZP = -1
REQ_OUT_SCALE = 0.00390625
REQ_OUT_ZP = -128


def sha256_file(p: Path) -> str:
    h = hashlib.sha256()
    with p.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def verify_c_array(cc_path: Path, tflite_path: Path) -> bool:
    """Reconstruct bytes from model_data.cc and compare with the tflite."""
    text = cc_path.read_text(encoding="utf-8", errors="replace")
    # unsigned char g_wall_e_junior_model[] = { 0x1a, ... };
    m = re.search(r"\{([^}]+)\}", text, re.S)
    if not m:
        print("CARRAY: FAIL (no initializer found)")
        return False
    vals = re.findall(r"0x([0-9a-fA-F]{1,2})", m.group(1))
    data = bytes(int(v, 16) for v in vals)
    orig = tflite_path.read_bytes()
    ok = data == orig
    print(f"CARRAY: {'MATCH' if ok else 'MISMATCH'} - {len(data)} bytes vs "
          f"{len(orig)} bytes tflite")
    if ok:
        print(f"CARRAY sha256: {hashlib.sha256(data).hexdigest()}")
    return ok


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--model", type=Path,
                    default=REPO_ROOT / "AI_TRAINING/models/wall_e_junior_int8.tflite")
    ap.add_argument("--image", type=Path, required=True)
    ap.add_argument("--cc", type=Path, default=MODEL_DIR / "model_data.cc")
    args = ap.parse_args()

    import tensorflow as tf

    # 1) Load model + verify quantization parameters (requirements 5 & 6).
    interp = tf.lite.Interpreter(model_path=str(args.model))
    interp.allocate_tensors()
    inp = interp.get_input_details()[0]
    out = interp.get_output_details()[0]
    in_scale, in_zp = inp["quantization"]
    out_scale, out_zp = out["quantization"]
    print(f"input : shape={inp['shape']} dtype={np.dtype(inp['dtype']).name} "
          f"scale={in_scale!r} zp={in_zp}")
    print(f"output: shape={out['shape']} dtype={np.dtype(out['dtype']).name} "
          f"scale={out_scale!r} zp={out_zp}")

    quant_ok = (
        abs(in_scale - REQ_IN_SCALE) < 1e-9 and in_zp == REQ_IN_ZP and
        abs(out_scale - REQ_OUT_SCALE) < 1e-12 and out_zp == REQ_OUT_ZP and
        tuple(inp["shape"]) == (1, 96, 96, 3) and tuple(out["shape"]) == (1, 4)
    )
    print(f"QUANT CHECK (req 5/6): {'PASS' if quant_ok else 'FAIL'}")
    if not quant_ok:
        return 2

    # 2) Desktop preprocessing on the held-out image (training pipeline).
    img = Image.open(args.image).convert("RGB")
    src_w, src_h = img.size
    resized = img.resize((96, 96), Image.BILINEAR)
    arr = np.asarray(resized, dtype=np.float32)          # RGB, 0..255
    norm = (arr / 127.5) - 1.0                            # mobilenet_v1
    # Match preprocessing.quantize_input_for_tflite EXACTLY: divide, add
    # zero_point, then TRUNCATE toward zero via .astype(int8) - no rounding.
    q = np.clip(norm / in_scale + in_zp, -128, 127).astype(np.int8)
    print(f"source image: {args.image.name} {src_w}x{src_h} RGB")

    # 3) Desktop INT8 inference -> expected probabilities.
    interp.set_tensor(inp["index"], q[np.newaxis, ...])
    interp.invoke()
    raw = interp.get_tensor(out["index"])[0].astype(np.float32)
    probs = (raw - out_zp) * out_scale
    s = probs.sum()
    if abs(s - 1.0) > 0.05:
        e = np.exp(probs - probs.max())
        probs = e / e.sum()
    print("expected probs:", ", ".join(f"{p:.4f}" for p in probs))
    print("expected argmax:", ["wet", "dry", "metal", "plastic"][int(probs.argmax())])

    # 4) Write firmware fixture header.
    MODEL_DIR.mkdir(parents=True, exist_ok=True)
    FIXTURE_DIR.mkdir(parents=True, exist_ok=True)
    hdr = []
    hdr.append("// AUTO-GENERATED by AI_TRAINING/tools/make_known_image_fixture.py")
    hdr.append(f"// source: {args.image.name} ({src_w}x{src_h} RGB)")
    hdr.append(f"// model : {args.model.name}")
    hdr.append(f"// tflite sha256: {sha256_file(args.model)}")
    hdr.append(f"// input quant : scale={in_scale} zp={in_zp}")
    hdr.append(f"// output quant: scale={out_scale} zp={out_zp}")
    hdr.append("#pragma once")
    hdr.append("#include <stdint.h>")
    hdr.append("")
    hdr.append(f'static const char wej_known_image_name[] = "{args.image.name}";')
    hdr.append("")
    hdr.append(f"static const int wej_known_image_input_len = {q.size};")
    hdr.append("static const int8_t wej_known_image_input[] = {")
    flat = q.flatten().tolist()
    for i in range(0, len(flat), 32):
        hdr.append("  " + ",".join(str(v) for v in flat[i:i + 32]) + ",")
    hdr.append("};")
    hdr.append("")
    hdr.append("static const float wej_known_image_expected_probs[4] = {")
    hdr.append("  " + ", ".join(f"{p:.6f}f" for p in probs) + "};")
    hdr.append("")
    (MODEL_DIR / "known_image_input.h").write_text("\n".join(hdr) + "\n",
                                                    encoding="utf-8")
    print(f"wrote {MODEL_DIR / 'known_image_input.h'}")

    # 5) Write C++ parity-test fixtures (raw RGB888 + expected int8 input).
    src_rgb = np.asarray(img, dtype=np.uint8)            # H x W x 3
    (FIXTURE_DIR / "known_image.rgb").write_bytes(src_rgb.tobytes())
    (FIXTURE_DIR / "known_image_dims.txt").write_text(
        f"{src_w} {src_h}\n", encoding="utf-8")
    (FIXTURE_DIR / "expected_input_int8.bin").write_bytes(q.tobytes())
    (FIXTURE_DIR / "expected_probs.txt").write_text(
        f"source={args.image.name}\nsize={src_w}x{src_h}\n"
        f"tflite_sha256={sha256_file(args.model)}\n"
        + "\n".join(f"{n}={p:.6f}" for n, p in
                    zip(["wet", "dry", "metal", "plastic"], probs)) + "\n",
        encoding="utf-8")
    print(f"wrote fixtures to {FIXTURE_DIR}")

    # 6) C-array integrity (requirement 2).
    if args.cc.exists():
        ok = verify_c_array(args.cc, args.model)
        if not ok:
            return 3
    else:
        print(f"CARRAY: {args.cc} not found (run export first)")

    print("FIXTURE GENERATION: PASS" if quant_ok else "FIXTURE GENERATION: FAIL")
    return 0


if __name__ == "__main__":
    sys.exit(main())
