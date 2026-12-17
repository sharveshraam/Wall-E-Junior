from __future__ import annotations

import sys
from pathlib import Path

# Make AI_TRAINING importable
AI_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(AI_ROOT))

import config


def test_class_names_are_configurable_list():
    assert isinstance(config.CLASS_NAMES, list)
    assert len(config.CLASS_NAMES) >= 2
    assert len(config.CLASS_NAMES) == len(set(config.CLASS_NAMES)), "duplicate class names"


def test_default_labels_match_current_poc():
    # Canonical 4-class project taxonomy (user-confirmed). Order matters because
    # it defines model output indices and firmware label mapping.
    assert config.CLASS_NAMES == ["wet", "dry", "metal", "plastic"]


def test_no_biodegradable_label():
    lowered = [c.lower() for c in config.CLASS_NAMES]
    assert "biodegradable" not in lowered
    assert "bio" not in lowered


def test_num_classes_matches():
    assert config.NUM_CLASSES == len(config.CLASS_NAMES)


def test_input_shape_consistent():
    assert config.INPUT_SHAPE == (config.IMAGE_HEIGHT, config.IMAGE_WIDTH, config.IMAGE_CHANNELS)
    assert config.IMAGE_HEIGHT == config.IMAGE_SIZE
    assert config.IMAGE_WIDTH == config.IMAGE_SIZE


def test_split_ratios_sum_to_one():
    total = config.TRAIN_RATIO + config.VAL_RATIO + config.TEST_RATIO
    assert abs(total - 1.0) < 1e-9


def test_decision_rules_not_frozen():
    # The project requires rules to be confirmed before freezing.
    assert config.DECISION_RULES_PENDING is True


def test_paths_are_under_ai_root():
    assert config.AI_ROOT == AI_ROOT
    assert config.RAW_DATASET_DIR == AI_ROOT / "dataset" / "raw"
    assert config.PROCESSED_DATASET_DIR == AI_ROOT / "dataset" / "processed"
