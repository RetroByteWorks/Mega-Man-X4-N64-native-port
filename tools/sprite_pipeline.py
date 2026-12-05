
import cv2
import numpy as np
from pathlib import Path

# Project paths
input_file = "assets/MMX4 X.png"
output_file = "output/green_background_test.png"

# Load original image
image = cv2.imread(input_file, cv2.IMREAD_COLOR)

if image is None:
    raise FileNotFoundError(f"Could not open {input_file}")

height, width = image.shape[:2]

# Sample the top-left background color
background_color = image[0, 0].astype(np.int16)

# Find pixels similar to the background color
difference = np.abs(
    image.astype(np.int16) - background_color
)

mask = np.all(difference <= 12, axis=2).astype(np.uint8)

# Find connected regions
count, labels = cv2.connectedComponents(mask, connectivity=8)

# Identify regions touching the image border
background_regions = set(labels[0, :])
background_regions.update(labels[-1, :])
background_regions.update(labels[:, 0])
background_regions.update(labels[:, -1])

# Make only those connected regions transparent
alpha = np.full((height, width), 255, dtype=np.uint8)

# Identify both green background shades (OpenCV uses BGR)
green_colors = [
    np.array([83, 111, 58], dtype=np.int16),  # #3A6F53
    np.array([74, 166, 83], dtype=np.int16),  # #53A64A
]

green_mask = np.zeros((height, width), dtype=bool)

for color in green_colors:
    difference = np.abs(image.astype(np.int16) - color)
green_mask |= np.all(difference <= 8, axis=2)

# Find connected green regions
green_count, green_labels, green_stats, _ = cv2.connectedComponentsWithStats(
    green_mask.astype(np.uint8),
    connectivity=8
)

# Remove only larger green regions
minimum_area = 100

for region in range(1, green_count):
    area = green_stats[region, cv2.CC_STAT_AREA]

    if area >= minimum_area:
        alpha[green_labels == region] = 0

for region in background_regions:
    if region != 0:
        alpha[labels == region] = 0

# Save as transparent PNG
output = cv2.cvtColor(image, cv2.COLOR_BGR2BGRA)
output[:, :, 3] = alpha

Path("output").mkdir(exist_ok=True)
cv2.imwrite(output_file, output)

print("Background test complete!")
print(f"Image size: {width} x {height}")
print(f"Background color: {background_color.tolist()}")
print(f"Saved: {output_file}")
