from __future__ import annotations

import json
import os
from pathlib import Path

os.environ.setdefault("TF_CPP_MIN_LOG_LEVEL", "2")

import matplotlib

matplotlib.use("Agg")

import matplotlib.pyplot as plt
import numpy as np
import tensorflow as tf
from sklearn.metrics import ConfusionMatrixDisplay, confusion_matrix
from sklearn.model_selection import train_test_split


SEED = 42
SAMPLE_RATE_HZ = 8000
WINDOW_SIZE = 256
CLASS_FREQUENCIES_HZ = (400, 800, 1600)
SAMPLES_PER_CLASS = 600
EPOCHS = 12
OUTPUT_DIR = Path(__file__).resolve().parents[1] / "Training" / "output"


def generate_dataset() -> tuple[np.ndarray, np.ndarray]:
    """Create noisy sine-wave windows for a first end-to-end exercise."""
    rng = np.random.default_rng(SEED)
    time_s = np.arange(WINDOW_SIZE, dtype=np.float32) / SAMPLE_RATE_HZ
    signals: list[np.ndarray] = []
    labels: list[int] = []

    for class_id, frequency_hz in enumerate(CLASS_FREQUENCIES_HZ):
        for _ in range(SAMPLES_PER_CLASS):
            amplitude = rng.uniform(0.5, 1.2)
            phase = rng.uniform(0.0, 2.0 * np.pi)
            dc_offset = rng.uniform(-0.25, 0.25)
            noise_std = rng.uniform(0.03, 0.15)

            signal = amplitude * np.sin(2.0 * np.pi * frequency_hz * time_s + phase)
            signal += 0.12 * amplitude * np.sin(
                2.0 * np.pi * 2.0 * frequency_hz * time_s + phase * 0.5
            )
            signal += dc_offset
            signal += rng.normal(0.0, noise_std, WINDOW_SIZE)

            # The same preprocessing must later be reproduced on the MCU.
            signal = signal.astype(np.float32)
            signal -= np.mean(signal)
            signal /= np.max(np.abs(signal)) + 1e-6

            signals.append(signal[:, np.newaxis])
            labels.append(class_id)

    x = np.asarray(signals, dtype=np.float32)
    y = np.asarray(labels, dtype=np.int32)

    order = rng.permutation(len(y))
    return x[order], y[order]


def build_model() -> tf.keras.Model:
    """Build a small network that can later fit on an STM32F407."""
    model = tf.keras.Sequential(
        [
            tf.keras.layers.Input(shape=(WINDOW_SIZE, 1)),
            tf.keras.layers.Conv1D(8, 9, strides=2, padding="same", activation="relu"),
            tf.keras.layers.MaxPooling1D(2),
            tf.keras.layers.Conv1D(16, 7, strides=2, padding="same", activation="relu"),
            tf.keras.layers.GlobalAveragePooling1D(),
            tf.keras.layers.Dense(len(CLASS_FREQUENCIES_HZ), activation="softmax"),
        ],
        name="signal_classifier",
    )
    model.compile(
        optimizer="adam",
        loss="sparse_categorical_crossentropy",
        metrics=["accuracy"],
    )
    return model


def save_example_plot(x: np.ndarray, y: np.ndarray) -> None:
    fig, axes = plt.subplots(len(CLASS_FREQUENCIES_HZ), 1, figsize=(9, 7), sharex=True)
    for class_id, (axis, frequency_hz) in enumerate(
        zip(axes, CLASS_FREQUENCIES_HZ, strict=True)
    ):
        sample_index = int(np.flatnonzero(y == class_id)[0])
        axis.plot(x[sample_index, :, 0], linewidth=1.0)
        axis.set_title(f"Class {class_id}: {frequency_hz} Hz")
        axis.set_ylabel("Normalized")
        axis.grid(alpha=0.25)
    axes[-1].set_xlabel("Sample")
    fig.tight_layout()
    fig.savefig(OUTPUT_DIR / "example_signals.png", dpi=150)
    plt.close(fig)


def save_training_plot(history: tf.keras.callbacks.History) -> None:
    fig, axes = plt.subplots(1, 2, figsize=(10, 4))
    axes[0].plot(history.history["loss"], label="train")
    axes[0].plot(history.history["val_loss"], label="validation")
    axes[0].set_title("Loss")
    axes[0].set_xlabel("Epoch")
    axes[0].legend()
    axes[0].grid(alpha=0.25)

    axes[1].plot(history.history["accuracy"], label="train")
    axes[1].plot(history.history["val_accuracy"], label="validation")
    axes[1].set_title("Accuracy")
    axes[1].set_xlabel("Epoch")
    axes[1].legend()
    axes[1].grid(alpha=0.25)

    fig.tight_layout()
    fig.savefig(OUTPUT_DIR / "training_history.png", dpi=150)
    plt.close(fig)


def save_confusion_matrix(model: tf.keras.Model, x_test: np.ndarray, y_test: np.ndarray) -> None:
    predictions = np.argmax(model.predict(x_test, verbose=0), axis=1)
    matrix = confusion_matrix(y_test, predictions)
    labels = [f"{frequency} Hz" for frequency in CLASS_FREQUENCIES_HZ]
    display = ConfusionMatrixDisplay(matrix, display_labels=labels)
    display.plot(cmap="Blues", values_format="d")
    display.figure_.tight_layout()
    display.figure_.savefig(OUTPUT_DIR / "confusion_matrix.png", dpi=150)
    plt.close(display.figure_)


def export_int8_tflite(model: tf.keras.Model, representative_x: np.ndarray) -> bytes:
    def representative_dataset():
        for sample in representative_x[:200]:
            yield [sample[np.newaxis, ...].astype(np.float32)]

    converter = tf.lite.TFLiteConverter.from_keras_model(model)
    converter.optimizations = [tf.lite.Optimize.DEFAULT]
    converter.representative_dataset = representative_dataset
    converter.target_spec.supported_ops = [tf.lite.OpsSet.TFLITE_BUILTINS_INT8]
    converter.inference_input_type = tf.int8
    converter.inference_output_type = tf.int8
    return converter.convert()


def main() -> None:
    np.random.seed(SEED)
    tf.random.set_seed(SEED)
    OUTPUT_DIR.mkdir(parents=True, exist_ok=True)

    print("1/5 Generating synthetic signals...")
    x, y = generate_dataset()
    x_train, x_test, y_train, y_test = train_test_split(
        x,
        y,
        test_size=0.2,
        random_state=SEED,
        stratify=y,
    )
    print(f"    train={len(y_train)}, test={len(y_test)}, input={x_train.shape[1:]}")
    save_example_plot(x, y)

    print("2/5 Building the 1D CNN...")
    model = build_model()
    model.summary()

    print("3/5 Training...")
    history = model.fit(
        x_train,
        y_train,
        validation_split=0.2,
        epochs=EPOCHS,
        batch_size=32,
        verbose=2,
    )
    save_training_plot(history)

    print("4/5 Evaluating...")
    test_loss, test_accuracy = model.evaluate(x_test, y_test, verbose=0)
    print(f"    test loss={test_loss:.4f}, test accuracy={test_accuracy:.2%}")
    save_confusion_matrix(model, x_test, y_test)

    print("5/5 Exporting Keras and full-INT8 TFLite models...")
    keras_path = OUTPUT_DIR / "signal_model.keras"
    tflite_path = OUTPUT_DIR / "signal_model_int8.tflite"
    model.save(keras_path)
    tflite_model = export_int8_tflite(model, x_train)
    tflite_path.write_bytes(tflite_model)

    metadata = {
        "sample_rate_hz": SAMPLE_RATE_HZ,
        "window_size": WINDOW_SIZE,
        "classes": [f"{frequency}_hz" for frequency in CLASS_FREQUENCIES_HZ],
        "preprocessing": "subtract_mean_then_divide_by_max_abs",
        "test_accuracy": float(test_accuracy),
        "keras_model_bytes": keras_path.stat().st_size,
        "int8_tflite_bytes": tflite_path.stat().st_size,
    }
    (OUTPUT_DIR / "model_metadata.json").write_text(
        json.dumps(metadata, indent=2), encoding="utf-8"
    )

    print(f"    Keras model: {keras_path}")
    print(f"    INT8 model:  {tflite_path} ({len(tflite_model)} bytes)")
    print(f"    Plots:       {OUTPUT_DIR}")
    print("Done.")


if __name__ == "__main__":
    main()
