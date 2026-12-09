"""YAMNet の重み (yamnet.pth) を ONNX に書き出す。
入力: log-mel パッチ [N, 1, 96, 64]  出力: 521 クラスの確率 [N, 521]
使い方: python3 -I export_onnx.py yamnet.pth yamnet.onnx"""
import sys
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import torch
from yamnet_model import YAMNet


def main(weights, out):
    m = YAMNet()
    state = torch.load(weights, map_location="cpu", weights_only=True)
    m.load_state_dict(state)
    m.eval()
    torch.onnx.export(m, torch.zeros(1, 1, 96, 64), out, input_names=["patch"],
                      output_names=["probs"], dynamic_axes={"patch": {0: "n"}, "probs": {0: "n"}},
                      opset_version=17, dynamo=False)
    print("wrote", out)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
