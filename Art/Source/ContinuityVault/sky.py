"""Bake a stationary desert sky and its lighting into one linear Radiance panorama."""
from pathlib import Path

import numpy as np


def bake(out):
    rng = np.random.default_rng(731)
    grid = rng.random((256,256),dtype=np.float32)
    def noise(x,y):
        i,j = np.floor(x).astype(np.int32),np.floor(y).astype(np.int32)
        u,v = x-i,y-j
        u,v = u*u*(3-2*u),v*v*(3-2*v)
        a = grid[j%256,i%256]*(1-u)+grid[j%256,(i+1)%256]*u
        b = grid[(j+1)%256,i%256]*(1-u)+grid[(j+1)%256,(i+1)%256]*u
        return a*(1-v)+b*v
    def clouds(x,y):
        warp = noise(x*.53+9,y*.53-12)
        x,y = x+warp*1.28,y-warp*.80
        acc,weight = 0,.52
        for _ in range(7):
            acc += weight*noise(x,y)
            x,y = x*1.91-y*.61+18,x*.61+y*1.91-22
            weight *= .49
        return acc
    width,height = 2048,1024
    longitude = (np.arange(width,dtype=np.float32)+.5)*np.pi*2/width
    latitudes = np.pi*(.5-(np.arange(height,dtype=np.float32)+.5)/height)
    rgb = np.empty((height,width,3),dtype=np.float32)
    low = np.array([4150,4210,4650])
    high = np.array([780,1190,2360])
    for row in range(0,height,64):
        elevation = latitudes[row:row+64,None]
        z = np.sin(elevation)
        x,y = np.cos(elevation)*np.cos(longitude),np.cos(elevation)*np.sin(longitude)
        altitude = np.maximum(z,0)
        sky = high+(low-high)*np.exp(-3.4*altitude[...,None])
        # Project onto a high cloud deck. Angular detail compresses into the dusty horizon.
        u,v = x/(altitude+.085),y/(altitude+.085)
        field = clouds(u*1.45+19,v*2.25+40)
        density = np.clip((field-.505)*6.5,0,1)
        density = density*density*(3-2*density)
        cirrus = np.clip((clouds(u*.71-4,v*3.5+7)-.56)*3.1,0,1)
        relief = np.clip(.55+6*(field-clouds(u*1.45+19.08,v*2.25+40.11)),0,1)
        lit = np.array([3750,3880,4300])+relief[...,None]*np.array([5850,4950,3780])
        haze = np.clip(altitude/.18,0,1)
        sky = sky*(1-.24*cirrus[...,None])+np.array([5800,5800,6040])*.24*cirrus[...,None]
        sky = sky*(1-(density*haze)[...,None])+lit*(density*haze)[...,None]
        # Reflected desert light in the lower hemisphere fills metal and shaded faces.
        below = np.clip(-z*8,0,1)[...,None]
        rgb[row:row+64] = sky*(1-below)+np.array([650,480,340])*below
    # Radiance RGBE with literal RLE packets. Unreal imports this long/lat image as a TextureCube.
    peak = rgb.max(axis=2)
    mantissa,exponent = np.frexp(peak)
    rgbe = np.empty((height,width,4),dtype=np.uint8)
    rgbe[:,:,:3] = np.clip(rgb*(mantissa*256/peak)[...,None],0,255).astype(np.uint8)
    rgbe[:,:,3] = exponent+128
    with Path(out).open("wb") as stream:
        stream.write(b"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n")
        stream.write(f"-Y {height} +X {width}\n".encode())
        for line in rgbe:
            stream.write(bytes((2,2,width>>8,width&255)))
            for channel in line.T:
                for i in range(0,width,128):
                    packet = channel[i:i+128]
                    stream.write(bytes((len(packet),))+packet.tobytes())
