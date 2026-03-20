# ML Models & Training

## Pre-trained Models (Ready to Use)

| File | Size | Use |
|---|---|---|
| `road_event_cnn_int8.tflite` | ~36KB | Deploy on ESP32 directly |
| `road_event_cnn_model.h` | ~3.1MB | `#include` in Arduino sketch |
| `label_encoder.pkl` | <1KB | Decode predicted class index → name |
| `model_metadata.pkl` | <1KB | Input shape, feature names, class list |

### Classes
```python
['Normal', 'Pothole', 'RoughRoad', 'SpeedBreaker']
```

---

## Training Scripts

### `train_pi_kit_cnn_model.py` — Cloud CNN (Vertex AI)
- **Use:** Google Colab (requires GPU for speed)
- **Input data:** Excel `.xlsx` with columns:
  `FL_X, FL_Y, FL_Z, FL_G, FR_X, FR_Y, FR_Z, FR_G, RL_X, RL_Y, RL_Z, RL_G, RR_X, RR_Y, RR_Z, RR_G, RoadClass_Physics_v3`
- **Architecture:** Dual-input CNN (raw signal + RMS features)
- **Output:** Keras model → deploy to Vertex AI

```python
# Key config at top of file
WINDOW_SIZE = 120        # 120 samples per window
STRIDE      = 60         # 50% overlap
TARGET_PER_CLASS = 50    # augment to this count per class
STOP_ACCURACY = 0.95     # early stop at 95% accuracy
```

### `train_edge_model_single_sensor.py` — Edge MLP (ESP32)
- **Use:** Google Colab
- **Input data:** Same Excel format, uses only `FL_X, FL_Y, FL_Z, FL_G`
- **Architecture:** Feature extraction (RMS, mean, std, peak, ZCR) → Dense MLP
- **Output:** `road_event_mlp_int8.tflite` + `road_event_mlp_model.h`

```python
# Key config
WINDOW_SIZE = 120   # sliding window size
STRIDE      = 60    # step size
```

---

## Run Training in Google Colab

1. Open [colab.research.google.com](https://colab.research.google.com)
2. **File → Upload notebook** → select the `.py` training file
3. Run the first cell — it will ask you to upload your `.xlsx` data file
4. Run all cells
5. At the end, model files download automatically

---

## Using the TFLite Model in Python

```python
import tensorflow as tf
import numpy as np
import pickle

# Load model
interpreter = tf.lite.Interpreter(model_path="road_event_cnn_int8.tflite")
interpreter.allocate_tensors()

# Load class names
with open("label_encoder.pkl", "rb") as f:
    le = pickle.load(f)

# Build 16-feature input
features = np.array([[
    0.12, 0.08, 0.95, 0.97,  # node1: ax, ay, az, g_total
    0.15, 0.10, 0.92, 0.96,  # node2
    0.11, 0.09, 0.94, 0.95,  # node3
    0.13, 0.07, 0.91, 0.92   # node4
]], dtype=np.float32)

input_details  = interpreter.get_input_details()
output_details = interpreter.get_output_details()

interpreter.set_tensor(input_details[0]['index'], features)
interpreter.invoke()

output = interpreter.get_tensor(output_details[0]['index'])
predicted = le.inverse_transform([np.argmax(output)])[0]
confidence = float(np.max(output))

print(f"Hazard: {predicted} | Confidence: {confidence:.2f}")
```
