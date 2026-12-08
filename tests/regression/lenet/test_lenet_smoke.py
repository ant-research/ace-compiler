"""
LeNet FHE inference smoke tests.

Follows the ResNet smoke test route (tests/regression/resnet/test_resnet_smoke.py)
for the LeNet CNN: uses the pre-profiled ReLU VR data (lenet/profiles/*.json)
via ModelSpec::get_vr_profile() and the bundled sample image
(tests/regression/data/cifar10_sample.npz), compiles on ant (CPU) and
phantom (CUDA), then asserts FHE argmax matches plaintext on the SAME
model instance.

Do NOT compile with profile_relu=True (built-in profiling): it derives the
ReLU polynomial VR interval from the single example image, which is too
narrow — CKKS noise pushes activations outside the fitted range and the
ant predictions diverge from plaintext (b1b80d54 fixed the same bug in the
benchmark suite).

Backends: ant (CPU) and phantom (CUDA). ace-CUDA is intentionally not
covered (single-GEMM/conv inference hits known ace errors).

Run examples:
    pytest tests/regression/lenet/test_lenet_smoke.py -k "phantom"     # phantom only
    pytest tests/regression/lenet/test_lenet_smoke.py -k "ant"         # ant-cpu (slow)
    pytest tests/regression/lenet/test_lenet_smoke.py -m "not slow"    # skip slow (ant) tests
"""

import copy
from pathlib import Path

import numpy as np
import pytest
import torch
from utils import requires_gpu

from ace import fhe
from ace.model.spec_lenet import ALL_LENET_SPECS


def _phantom_available():
    try:
        from ace.fhe.backend import get_library_impl

        return get_library_impl("phantom", device="cuda").check_available()
    except Exception:
        return False


# Bundled sample image (normalized CIFAR-10 [1, 3, 32, 32]): same route as
# tests/regression/resnet/test_resnet_smoke.py. Byte-identical to
# spec.example_inputs (offset-0 test image), so the compiled artifact /
# cache stays compatible.
_SAMPLE_DATA = {
    "cifar10": Path(__file__).parent.parent / "data" / "cifar10_sample.npz",
}


def _load_sample_image(spec):
    """Load the bundled sample image matching the spec's dataset."""
    dataset = spec.dataset
    if dataset not in _SAMPLE_DATA:
        raise ValueError(f"No sample data for dataset: {dataset}")
    data = np.load(_SAMPLE_DATA[dataset])
    return torch.from_numpy(data["image"])  # [1, 3, 32, 32]


def _compile_lenet(spec, sample_input, library="ant", device="cpu"):
    """Compile a LeNet model with pre-profiled VR data from ModelSpec.

    Uses the full-dataset VR profile (lenet/profiles/*.json) which gives
    the ReLU polynomial adequate headroom for CKKS noise; falls back to
    profile_relu=True only if no profile file is available.

    Returns (prog, model) — model is the SAME instance compiled, so
    plaintext uses identical weights.
    """
    model = spec.create_model()
    model.eval()

    kwargs = {}
    if spec.compile_options and library in spec.compile_options:
        kwargs = copy.deepcopy(spec.compile_options[library])

    # Pre-profiled VR from the full dataset (ResNet route). The node names
    # in profiles/*.json match the compiled IR (verified in b1b80d54).
    vr_file = spec.get_vr_profile()
    if vr_file is not None:
        kwargs["relu_vr_file"] = vr_file
    else:
        kwargs["profile_relu"] = True

    compiled = fhe.compile(
        frontend="torch",
        library=library,
        device=device,
        encrypt_inputs=spec.encrypt_inputs,
        **kwargs,
    )(model)

    prog = compiled.fhe_compile((sample_input,))
    return prog, model


def _assert_fhe_matches_plaintext(prog, model, sample_input, spec_name):
    """Run ciphertext (FHERuntime) and plaintext inference, assert class match."""
    with torch.no_grad():
        plain_output = model(sample_input)
    plain_pred = plain_output.argmax(dim=1).item()

    runner = fhe.FHERuntime(prog.package)
    fhe_output = runner.run(sample_input)
    runner.finalize()

    assert fhe_output is not None, f"{spec_name}: FHE inference returned None"
    assert isinstance(fhe_output, torch.Tensor), f"{spec_name}: expected Tensor, got {type(fhe_output)}"

    fhe_pred = fhe_output.flatten().argmax().item()
    print(f"[{spec_name}] plaintext={plain_pred}, fhe={fhe_pred}")
    assert fhe_pred == plain_pred, f"{spec_name}: FHE prediction {fhe_pred} != plaintext {plain_pred}"


# ============================================================================
# Phantom (CUDA) — user's priority
# ============================================================================


@requires_gpu
@pytest.mark.slow
@pytest.mark.parametrize("spec", ALL_LENET_SPECS, ids=lambda s: s.name)
def test_smoke_phantom(spec):
    """LeNet FHE inference on phantom-cuda."""
    if not _phantom_available():
        pytest.skip("phantom-cuda compiler not available")
    sample = _load_sample_image(spec)
    prog, model = _compile_lenet(spec, sample, library="phantom", device="cuda")
    _assert_fhe_matches_plaintext(prog, model, sample, spec.name)


# ============================================================================
# Ant (CPU) - slow
# ============================================================================


@pytest.mark.slow
@pytest.mark.parametrize("spec", ALL_LENET_SPECS, ids=lambda s: s.name)
def test_smoke_ant(spec):
    """LeNet FHE inference on ant-cpu (slow)."""
    sample = _load_sample_image(spec)
    prog, model = _compile_lenet(spec, sample, library="ant", device="cpu")
    _assert_fhe_matches_plaintext(prog, model, sample, spec.name)