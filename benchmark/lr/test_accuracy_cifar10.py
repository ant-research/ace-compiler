# benchmark/lr/test_accuracy_cifar10.py
#
# Copyright (c) Ant Group Co., Ltd
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# LR-on-CIFAR-10 FHE accuracy benchmarks.
#
# Same single-GEMM LR model as test_accuracy.py, but trained on CIFAR-10
# (3072 -> 10, see train_lr_cifar10.py) and evaluated on real CIFAR-10 test
# images instead of the synthetic toy input.
#
# Usage:
#   python3 benchmark/lr/train_lr_cifar10.py        # once, produces weights
#   pytest benchmark/lr/test_accuracy_cifar10.py -k "[phantom-cuda-100]" -v -s
#   pytest benchmark/lr/test_accuracy_cifar10.py --force-regen   # update baselines

import os

import pytest
import torch

from ace import fhe
from ace.fhe.config.spec import ModelSpec
from ace.model.lr import LogisticRegression

from _fixtures import TARGET_PARAMS, _compile_spec, _load_images

_WEIGHTS_FILE = os.path.join(os.path.dirname(__file__), "weights", "lr_3072x10_cifar10.pt")

INPUT_SIZE = 3072
# The vectorizer's k_pad constraint rejects K=3072 (see i4096_o10 supported
# shape), so images are zero-padded 3072 -> 4096. Zero columns in W make the
# GEMM output identical to the unpadded 3072-dim model.
PADDED_INPUT_SIZE = 4096
NUM_CLASSES = 10


def _load_cifar10_lr_weights(model: torch.nn.Module) -> None:
    """Load the 3072-dim weights into a 4096-dim model (zero-padded W columns)."""
    if not os.path.exists(_WEIGHTS_FILE):
        raise FileNotFoundError(
            f"CIFAR-10 LR weights not found: {_WEIGHTS_FILE}. Train them: "
            "python3 benchmark/lr/train_lr_cifar10.py"
        )
    state = torch.load(_WEIGHTS_FILE, map_location="cpu", weights_only=True)
    w = state["linear.weight"]  # [10, 3072]
    padded = torch.zeros(w.shape[0], PADDED_INPUT_SIZE, dtype=w.dtype)
    padded[:, : w.shape[1]] = w
    state["linear.weight"] = padded
    model.load_state_dict(state)
    model.eval()


def _make_lr_cifar10_spec(name: str) -> ModelSpec:
    # Deterministic normalized image as example input (first CIFAR-10 test image).
    example, _, _ = _load_images("cifar10", 1)
    x = example[0:1].reshape(1, INPUT_SIZE)
    x = torch.nn.functional.pad(x, (0, PADDED_INPUT_SIZE - INPUT_SIZE))
    return ModelSpec(
        name=name,
        model_class=LogisticRegression,
        example_inputs=(x,),
        encrypt_inputs=["x"],
        model_init_args=(PADDED_INPUT_SIZE, NUM_CLASSES),
        model_init_kwargs={"bias": True},
        model_post_init=_load_cifar10_lr_weights,
        expected_ops=["Gemm"],
        dataset="cifar10",
        # VEC:ms must cover the wide K=4096; default max_slots is too small
        # and trips the k_pad assert (tensor2vector_util.cxx:68).
        compile_options={
            "phantom": {"vec": {"ms": 32768}, "ckks": {"N": 65536}},
            "ant": {"vec": {"ms": 32768}, "ckks": {"N": 65536}},
        },
    )


LR_3072_CIFAR10 = _make_lr_cifar10_spec("lr_3072_cifar10")


@pytest.fixture(scope="session")
def compiled_lr(request):
    """Compile the CIFAR-10 LR once per (library, device)."""
    library, device = request.param
    program = _compile_spec(LR_3072_CIFAR10, library=library, device=device)
    return program, library, device


@pytest.fixture(scope="session")
def lr_cifar10_model():
    """Plaintext CIFAR-10 LR model for reference predictions (padded, == trained model)."""
    model = LogisticRegression(PADDED_INPUT_SIZE, NUM_CLASSES, bias=True)
    _load_cifar10_lr_weights(model)
    return model


@pytest.fixture(scope="session")
def lr_cifar10_images():
    """CIFAR-10 test images flattened + zero-padded to [N, 4096] (LR input), up to 1000."""
    images, labels, _ = _load_images("cifar10", 1000)
    x = images.reshape(len(labels), INPUT_SIZE)
    x = torch.nn.functional.pad(x, (0, PADDED_INPUT_SIZE - INPUT_SIZE))
    return x, labels


def _compute_accuracy_data(program, model, images, labels):
    """Run FHE inference and compute accuracy comparison dict."""
    n = len(labels)
    result = program.run_dataset(images[:n], labels[:n], top_k=1, verbose=False)

    plain_correct = 0
    fhe_match_count = 0
    mismatches = []
    with torch.no_grad():
        for i in range(n):
            plain_pred = model(images[i : i + 1]).argmax(dim=1).item()
            fhe_pred = result.predictions[i]
            if plain_pred == labels[i]:
                plain_correct += 1
            if fhe_pred == plain_pred:
                fhe_match_count += 1
            else:
                mismatches.append(i)

    data = {
        "fhe_correct": result.num_correct_top1,
        "plaintext_correct": plain_correct,
        "fhe_match_count": fhe_match_count,
        "top1_accuracy": round(result.top1_accuracy, 4),
        "num_images": n,
        "fhe_mismatch": sorted(mismatches),
    }
    print(
        f"\n  accuracy: top1={data['top1_accuracy']:.4f}  "
        f"fhe_correct={data['fhe_correct']}/{n}  "
        f"plain_correct={data['plaintext_correct']}/{n}  "
        f"fhe_vs_plain={data['fhe_match_count']}/{n}  "
        f"mismatch={data['fhe_mismatch'] or 'none'}"
    )
    return data


@pytest.mark.slow
class TestLRCifar10Accuracy:
    """LR-on-CIFAR-10 accuracy tests across backends."""

    @pytest.mark.parametrize("num_images", [1, 10, 100])
    @pytest.mark.parametrize("compiled_lr", TARGET_PARAMS, indirect=True)
    def test_accuracy(self, num_images, compiled_lr, lr_cifar10_model, lr_cifar10_images, data_regression):
        program, library, device = compiled_lr
        images, labels = lr_cifar10_images
        data = _compute_accuracy_data(program, lr_cifar10_model, images[:num_images], labels[:num_images])
        data_regression.check(data, f"lr_3072_cifar10_{library}_{device}_{num_images}img")