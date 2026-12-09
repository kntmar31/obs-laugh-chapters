"""YAMNet (MobileNet v1) のネットワーク定義。重みのキー名は torch_audioset の yamnet.pth に合わせている。"""
import torch
import torch.nn as nn
import torch.nn.functional as F

BN_EPS = 1e-4


class Conv2dSame(nn.Conv2d):
    """TF の padding='SAME' を再現する Conv2d"""

    def forward(self, x):
        pads = []
        for d in range(2):
            size = x.size(d + 2)
            k, s = self.kernel_size[d], self.stride[d]
            out = (size + s - 1) // s
            pads.append(max(0, (out - 1) * s + k - size))
        ph, pw = pads
        x = F.pad(x, [pw // 2, pw - pw // 2, ph // 2, ph - ph // 2])
        return F.conv2d(x, self.weight, self.bias, self.stride, 0, self.dilation, self.groups)


class ConvBnRelu(nn.Module):
    def __init__(self, conv):
        super().__init__()
        self.conv = conv
        self.bn = nn.BatchNorm2d(conv.out_channels, eps=BN_EPS)
        self.relu = nn.ReLU()

    def forward(self, x):
        return self.relu(self.bn(self.conv(x)))


class Conv(nn.Module):
    def __init__(self, stride, cin, cout):
        super().__init__()
        self.fused = ConvBnRelu(Conv2dSame(cin, cout, 3, stride, bias=False))

    def forward(self, x):
        return self.fused(x)


class SeparableConv(nn.Module):
    def __init__(self, stride, cin, cout):
        super().__init__()
        self.depthwise_conv = ConvBnRelu(Conv2dSame(cin, cin, 3, stride, groups=cin, bias=False))
        self.pointwise_conv = ConvBnRelu(Conv2dSame(cin, cout, 1, 1, bias=False))

    def forward(self, x):
        return self.pointwise_conv(self.depthwise_conv(x))


CONFIG = [(Conv, 2, 32), (SeparableConv, 1, 64), (SeparableConv, 2, 128), (SeparableConv, 1, 128),
          (SeparableConv, 2, 256), (SeparableConv, 1, 256), (SeparableConv, 2, 512),
          (SeparableConv, 1, 512), (SeparableConv, 1, 512), (SeparableConv, 1, 512),
          (SeparableConv, 1, 512), (SeparableConv, 1, 512), (SeparableConv, 2, 1024),
          (SeparableConv, 1, 1024)]


class YAMNet(nn.Module):
    def __init__(self):
        super().__init__()
        cin = 1
        self.names = []
        for i, (cls, stride, cout) in enumerate(CONFIG):
            name = f"layer{i + 1}"
            self.add_module(name, cls(stride, cin, cout))
            self.names.append(name)
            cin = cout
        self.classifier = nn.Linear(cin, 521)

    def forward(self, x):
        for n in self.names:
            x = getattr(self, n)(x)
        x = F.adaptive_avg_pool2d(x, 1).flatten(1)
        return torch.sigmoid(self.classifier(x))
