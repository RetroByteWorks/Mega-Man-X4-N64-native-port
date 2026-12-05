
import cv2
import numpy as np

image = cv2.imread("assets/MMX4 X.png")

# Exact green background color in OpenCV's BGR order
green = np.array([75, 165, 84], dtype=np.uint8)

# Find exact matches
mask = cv2.inRange(image, green, green)

count, labels, stats, centers = cv2.connectedComponentsWithStats(
    mask, connectivity=8
)

preview = image.copy()
found = 0

for i in range(1, count):
    x, y, w, h, area = stats[i]

    if area < 20:
        continue

    cv2.rectangle(
        preview,
        (x, y),
        (x + w, y + h),
        (0, 0, 255),
        2
    )

    found += 1

cv2.imwrite("output/exact_green_preview.png", preview)

print("Exact green regions:", found)
print("Saved output/exact_green_preview.png")
