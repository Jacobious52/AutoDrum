"""Decode the offline movie fixture, including its deliberately late voice and webcam buffers."""
from pathlib import Path
import array
import json
import math
import subprocess
import sys


def check(path):
    out = subprocess.check_output
    info = json.loads(out(['ffprobe', '-v', 'error', '-show_streams', '-of', 'json', path]))
    assert len(info['streams']) == 2
    v, a = sorted(info['streams'], key=lambda i: i['codec_type'], reverse=True)
    assert (v['codec_name'], v['width'], v['height']) == ('h264', 1920, 1080)
    rate = int(a['sample_rate'])
    assert (a['codec_name'], a['channels']) == ('aac', 2)
    assert rate in (44100, 48000)
    assert abs(float(a['duration']) - float(v['duration'])) <= .04
    frames = json.loads(out(['ffprobe', '-v', 'error', '-select_streams', 'v',
                             '-show_entries', 'frame=pts_time', '-of', 'json', path]))['frames']
    stamps = [float(f['pts_time']) for f in frames]
    assert stamps[0] == 0 and stamps[-1] > 3.87
    assert all(0 < y-x < .075 for x, y in zip(stamps, stamps[1:]))
    decode = ['ffmpeg', '-v', 'error', '-i', path]
    light = out(decode+['-vf', 'crop=128:128:200:460,scale=1:1,format=gray',
                         '-fps_mode', 'passthrough', '-f', 'rawvideo', '-'])
    flashes = [t for i, t in enumerate(stamps) if light[i] > 150 and (i == 0 or light[i-1] < 50)]
    assert len(flashes) == 4, flashes
    pcm = array.array('f', out(decode+['-f', 'f32le', '-']))
    assert len(pcm) == rate * 4 * 2
    errors = []
    for n, t in enumerate(flashes):
        for offset, targets in [(0, (400, 800)), (.5, (1200, 1200))]:
            begin = int((n+offset)*rate)
            for c, hz in enumerate(targets):
                channel = pcm[c::2]
                onset = next(i for i in range(max(0, begin - 1440), begin+1440) if abs(channel[i]) > .06)
                errors.append(abs(onset/rate - t - offset))
                signal = channel[begin+500:begin+5300]
                energy = sum(x*x for x in signal)
                power = sum(x*math.sin(i*2*math.pi*hz/rate) for i,x in enumerate(signal))**2
                power += sum(x*math.cos(i*2*math.pi*hz/rate) for i,x in enumerate(signal))**2
                assert energy > 30 and 2*power/(energy*len(signal)) > .98, (n, offset, c)
    assert max(errors) < .002, errors
    print(f'H.264 1080p + stereo AAC at {rate} Hz, {len(stamps)} frames. 4 flashes, 8 stereo/mic cues.'
          f' Max sync error in fixture {max(errors) * 1000:.2f} ms.')


if __name__ == '__main__':
    check(Path(sys.argv[1]))
