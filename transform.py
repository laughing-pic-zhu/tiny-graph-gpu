from PIL import Image

image = Image.open("xiaohuangji_gimp_64_gpl.png")
pixels = image.load()
img_width, img_height = image.size

out_file = open("xiaohuangji.bin", "wb")

for y in range(256):
  for x in range(128):
    if x < img_width and y < img_height:
      out_file.write(bytes([pixels[x, y]]))
    else:
      out_file.write(bytes([0]))

out_file.close()

print(f"Wrote 256x128 = 32768 bytes")
