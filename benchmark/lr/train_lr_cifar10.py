# benchmark/lr/train_lr_cifar10.py
#
# Copyright (c) Ant Group Co., Ltd
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# Train a 3072->10 logistic regression on CIFAR-10 (train split) and save
# fixed weights for the FHE accuracy benchmark (test_accuracy_cifar10.py).
#
# Normalization matches ace.model.dataset.load_cifar10_images (used at test
# time) so the model sees identically-preprocessed data in training.
#
# Usage:
#     python3 benchmark/lr/train_lr_cifar10.py

import os
import pickle

import numpy as np
import torch
import torch.nn as nn

from ace.model.dataset import CIFAR10_MEAN, CIFAR10_STD, _find_cifar10_test_batch
from ace.model.lr import LogisticRegression

_WEIGHTS_DIR = os.path.join(os.path.dirname(__file__), "weights")
_WEIGHTS_FILE = "lr_3072x10_cifar10.pt"

INPUT_SIZE = 3072
NUM_CLASSES = 10
SEED = 2026
EPOCHS = 10
BATCH = 256
LR = 0.01


def _load_cifar10_train():
    """Load CIFAR-10 train split (50000 x 3072) with test-time normalization."""
    data_dir = os.path.dirname(_find_cifar10_test_batch())
    xs, ys = [], []
    for i in range(1, 6):
        with open(os.path.join(data_dir, f"data_batch_{i}"), "rb") as f:
            d = pickle.load(f, encoding="bytes")
        xs.append(d[b"data"])
        ys.append(d[b"labels"])
    x = np.concatenate(xs).astype(np.float32) / 255.0
    y = np.concatenate(ys)
    x = (x.reshape(-1, 3, 32, 32) - CIFAR10_MEAN) / CIFAR10_STD
    return torch.from_numpy(x.reshape(-1, INPUT_SIZE)), torch.from_numpy(y).long()


def _load_cifar10_test():
    """Load full CIFAR-10 test split (10000 x 3072), same normalization."""
    with open(_find_cifar10_test_batch(), "rb") as f:
        d = pickle.load(f, encoding="bytes")
    x = d[b"data"].astype(np.float32) / 255.0
    x = (x.reshape(-1, 3, 32, 32) - CIFAR10_MEAN) / CIFAR10_STD
    return torch.from_numpy(x.reshape(-1, INPUT_SIZE)), torch.tensor(d[b"labels"]).long()


def main():
    os.makedirs(_WEIGHTS_DIR, exist_ok=True)
    torch.manual_seed(SEED)

    xs, ys = _load_cifar10_train()
    model = LogisticRegression(INPUT_SIZE, NUM_CLASSES, bias=True)
    opt = torch.optim.SGD(model.parameters(), lr=LR)
    g = torch.Generator().manual_seed(SEED)

    n = len(ys)
    for epoch in range(EPOCHS):
        perm = torch.randperm(n, generator=g)
        total, correct, loss_sum = 0, 0, 0.0
        for start in range(0, n, BATCH):
            idx = perm[start : start + BATCH]
            xb, yb = xs[idx], ys[idx]
            opt.zero_grad()
            logits = model(xb)
            loss = nn.functional.cross_entropy(logits, yb)
            loss.backward()
            opt.step()
            loss_sum += loss.item() * len(yb)
            total += len(yb)
            correct += (logits.argmax(dim=1) == yb).sum().item()
        print(f"epoch {epoch + 1:2d}/{EPOCHS}  train_loss={loss_sum / total:.4f}  train_acc={correct / total:.4f}")

    xte, yte = _load_cifar10_test()
    with torch.no_grad():
        logits = model(xte)
        test_acc = (logits.argmax(dim=1) == yte).float().mean().item()
        top2 = logits.topk(2, dim=1).values
        # Median top-1 margin, useful to reason about CKKS-noise flips.
        median_margin = (top2[:, 0] - top2[:, 1]).median().item()
    print(f"plaintext test acc (10000 imgs) = {test_acc:.4f}  median top1-top2 margin = {median_margin:.4f}")

    out = os.path.join(_WEIGHTS_DIR, _WEIGHTS_FILE)
    torch.save(model.state_dict(), out)
    print(f"saved weights -> {out}")


if __name__ == "__main__":
    main()