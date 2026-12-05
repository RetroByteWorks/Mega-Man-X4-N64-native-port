
import cv2
import numpy as np

input_file = "assets/MMX4 X.png"
output_file = "output/green_regions_preview.png"

# Load original sprite sheet
image = cv2.imread(input_file)

if image is None:
    raise FileNotFoundError(input_file)

# Convert image to HSV color space
hsv = cv2.cvtColor(image, cv2.COLOR_BGR2HSV)

# Identify green-colored pixels
lower_green = np.array([35, 70, 50])
upper_green = np.array([90, 255, 255])

mask = cv2.inRange(hsv, lower_green, upper_green)

# Find connected green regions
count, labels, stats, centers = cv2.connectedComponentsWithStats(
    mask, connectivity=8
)

preview = image.copy()
found = 0

for i in range(1, count):
    x, y, w, h, area = stats[i]

    # Ignore tiny green details
    if area < 150:
        continue

    cv2.rectangle(
        preview,
        (x, y),
        (x + w, y + h),
        (0, 0, 255),
        2
    )

    found += 1

print("Green regions detected:", found)

cv2.imwrite(output_file, preview)
print("Preview saved:", output_file)
