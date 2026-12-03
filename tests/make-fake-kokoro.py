#!/usr/bin/env python3
"""Makes tests/data/fake-kokoro.onnx (suite v0100i): a tiny stand-in for Kokoro's ONNX file with the same three inputs (tokens, style,
speed) and one output, so that the checks run the whole path (phonemes -> tokens -> ONNX Runtime -> PCM) without the real model.

  waveform[i] = tokens[i] * speed * 0.001 + mean(style)         (shape [1, N]: one sample per token, the two pad tokens included)

So a check can read the token ids back from the PCM (they came from the vocabulary), see the speed in it and the style row (its mean) that the
library chose by the number of tokens. Needs the Python packages onnx (not committed; run by hand: the output is committed).
  python3 tests/make-fake-kokoro.py tests/data/fake-kokoro.onnx
"""
import sys

import onnx
from onnx import TensorProto, helper

tokens = helper.make_tensor_value_info("tokens", TensorProto.INT64, [1, "n"])
style = helper.make_tensor_value_info("style", TensorProto.FLOAT, [1, 256])
speed = helper.make_tensor_value_info("speed", TensorProto.FLOAT, [1])
out = helper.make_tensor_value_info("waveform", TensorProto.FLOAT, [1, "n"])
scale = helper.make_tensor("scale", TensorProto.FLOAT, [1], [0.001])
nodes = [
    helper.make_node("Cast", ["tokens"], ["t"], to=TensorProto.FLOAT),
    helper.make_node("Mul", ["t", "speed"], ["ts"]),
    helper.make_node("Mul", ["ts", "scale"], ["tss"]),
    helper.make_node("ReduceMean", ["style"], ["m"], keepdims=1),
    helper.make_node("Add", ["tss", "m"], ["waveform"]),
]
graph = helper.make_graph(nodes, "fake-kokoro", [tokens, style, speed], [out], initializer=[scale])
model = helper.make_model(graph, opset_imports=[helper.make_opsetid("", 13)], producer_name="quillbinder-test")
model.ir_version = 8
onnx.checker.check_model(model)
onnx.save(model, sys.argv[1])
print("wrote", sys.argv[1])
