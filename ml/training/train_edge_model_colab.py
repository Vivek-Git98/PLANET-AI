# ============================================================
# ROAD EVENT DETECTION — SINGLE ACCEL + MLP (EDGE-SAFE)
# ============================================================

# -----------------------------
# STEP 0 — Imports
# -----------------------------
import numpy as np
import pandas as pd
import tensorflow as tf

from sklearn.preprocessing import LabelEncoder
from sklearn.model_selection import train_test_split
from sklearn.metrics import classification_report

from tensorflow.keras.layers import (
    Input, Dense, Dropout
)
from tensorflow.keras.models import Model
from tensorflow.keras.regularizers import l2
from tensorflow.keras.callbacks import EarlyStopping

from google.colab import files


# -----------------------------
# STEP 1 — Upload Excel
# -----------------------------
print("📂 Upload Excel file (.xlsx)")
uploaded = files.upload()
file_name = list(uploaded.keys())[0]

df = pd.read_excel(file_name, engine="openpyxl")
df.columns = df.columns.astype(str).str.strip()

print("✅ Loaded:", file_name)
print("Shape:", df.shape)


# -----------------------------
# STEP 2 — Single accelerometer
# -----------------------------
acc_columns = ["FL_X", "FL_Y", "FL_Z", "FL_G"]
label_col = "Class"

df = df[acc_columns + [label_col]]
df[acc_columns] = df[acc_columns].apply(pd.to_numeric, errors="coerce")
df.dropna(inplace=True)


# -----------------------------
# STEP 3 — Encode labels
# -----------------------------
le = LabelEncoder()
df["label_enc"] = le.fit_transform(df[label_col])

print("Label map:")
for c in le.classes_:
    print(c, "→", le.transform([c])[0])


# -----------------------------
# STEP 4 — Windowing + FEATURE EXTRACTION
# -----------------------------
WINDOW_SIZE = 120
STRIDE = 60

EVENT_PRIORITY = [
    le.transform(["Pothole"])[0],
    le.transform(["SpeedBreaker"])[0],
    le.transform(["RoughRoad"])[0],
    le.transform(["Normal"])[0],
]

def rms(x):
    return np.sqrt(np.mean(x ** 2))

def zcr(x):
    return np.mean(np.abs(np.diff(np.sign(x)))) / 2

X_feat, y = [], []

for i in range(0, len(df) - WINDOW_SIZE, STRIDE):
    window = df.iloc[i:i + WINDOW_SIZE]
    labels = set(window["label_enc"].values)

    for lbl in EVENT_PRIORITY:
        if lbl in labels:
            feats = []
            for c in acc_columns:
                sig = window[c].values
                feats.extend([
                    rms(sig),
                    np.mean(sig),
                    np.std(sig),
                    np.ptp(sig),
                    zcr(sig)
                ])
            X_feat.append(feats)
            y.append(lbl)
            break

X_feat = np.array(X_feat, dtype=np.float32)
y = np.array(y)

print("Feature matrix:", X_feat.shape)  # (N, 15)


# -----------------------------
# STEP 5 — Train / test split
# -----------------------------
X_train, X_test, y_train, y_test = train_test_split(
    X_feat, y,
    test_size=0.25,
    stratify=y,
    random_state=42
)


# -----------------------------
# STEP 6 — EDGE-SAFE MLP
# -----------------------------
input_layer = Input(shape=(X_train.shape[1],))

x = Dense(32, activation="relu", kernel_regularizer=l2(1e-4))(input_layer)
x = Dropout(0.4)(x)
x = Dense(16, activation="relu", kernel_regularizer=l2(1e-4))(x)

output = Dense(len(le.classes_), activation="softmax")(x)

model = Model(input_layer, output)

model.compile(
    optimizer="adam",
    loss="sparse_categorical_crossentropy",
    metrics=["accuracy"]
)

model.summary()


# -----------------------------
# STEP 7 — Train (ANTI-OVERFIT)
# -----------------------------
early_stop = EarlyStopping(
    monitor="val_loss",
    patience=5,
    restore_best_weights=True
)

model.fit(
    X_train,
    y_train,
    validation_data=(X_test, y_test),
    epochs=50,
    batch_size=16,
    callbacks=[early_stop],
    verbose=1
)


# -----------------------------
# STEP 8 — Evaluation
# -----------------------------
y_pred = np.argmax(model.predict(X_test), axis=1)
print(classification_report(y_test, y_pred, zero_division=0))


# ============================================================
# STEP 9 — KERAS → INT8 TFLITE (MLP)
# ============================================================
converter = tf.lite.TFLiteConverter.from_keras_model(model)
converter.optimizations = [tf.lite.Optimize.DEFAULT]

def rep_data():
    for i in range(min(100, len(X_train))):
        yield [X_train[i:i+1].astype(np.float32)]

converter.representative_dataset = rep_data
converter.target_spec.supported_ops = [tf.lite.OpsSet.TFLITE_BUILTINS_INT8]
converter.inference_input_type = tf.int8
converter.inference_output_type = tf.int8

tflite_model = converter.convert()

with open("road_event_mlp_int8.tflite", "wb") as f:
    f.write(tflite_model)

print("✅ INT8 TFLite saved")


# ============================================================
# STEP 10 — TFLITE → .H
# ============================================================
def tflite_to_h(tflite_path, header_path, var_name):
    data = open(tflite_path, "rb").read()
    with open(header_path, "w") as f:
        f.write(f"#ifndef {var_name.upper()}_H\n")
        f.write(f"#define {var_name.upper()}_H\n\n")
        f.write("#include <cstdint>\n\n")
        f.write(f"const unsigned char {var_name}[] = {{\n")
        for i, b in enumerate(data):
            if i % 12 == 0:
                f.write("\n ")
            f.write(f"0x{b:02x}, ")
        f.write("\n};\n\n")
        f.write(f"const unsigned int {var_name}_len = {len(data)};\n\n")
        f.write("#endif\n")

tflite_to_h(
    "road_event_mlp_int8.tflite",
    "road_event_mlp_model.h",
    "road_event_mlp_model"
)

print("✅ .h file generated")


# ============================================================
# STEP 11 — Download
# ============================================================
files.download("road_event_mlp_int8.tflite")
files.download("road_event_mlp_model.h")
