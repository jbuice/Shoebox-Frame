#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Turn OpenCV's YuNet face detector (MIT, Shiqi Yu) into the flat weight file used by src/faces.js.
usage: convert_yunet.py face_detection_yunet_2023mar.onnx assets/yunet.bin
Weights are written as float16, convolution by convolution in graph order (weights, then bias)."""
import hashlib, sys, numpy as np, onnx
from onnx import numpy_helper
MODEL = "8f2383e4dd3cfbb4553ea8718107fc0423210dc964f9f4280604804ed2552fa4"      # SHA-256 of the file in OpenCV Zoo
got = hashlib.sha256(open(sys.argv[1], "rb").read()).hexdigest()
if got != MODEL:
    sys.exit("REFUSED: another model file, SHA-256 " + got)
g = onnx.load(sys.argv[1]).graph
init = {i.name: numpy_helper.to_array(i) for i in g.initializer}
parts = []
for n in g.node:
    if n.op_type == "Conv":
        parts += [init[n.input[1]].ravel(), init[n.input[2]].ravel()]
w = np.concatenate(parts).astype(np.float32)
w.astype("<f2").tofile(sys.argv[2])
print(len(w), "weights")
