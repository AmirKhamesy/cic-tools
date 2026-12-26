#!/usr/bin/env python3
"""Makes PNG files of the pictures: pictures.py FROM TO. Needs Pillow"""
import glob, os, sys
from PIL import Image
os.makedirs(sys.argv[2], exist_ok=True)
for name in glob.glob(sys.argv[1] + '/*.ppm'):
    Image.open(name).save(os.path.join(sys.argv[2], os.path.basename(name)[:-3] + 'png'), optimize=True)
