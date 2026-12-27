#!/usr/bin/env python3
import subprocess, tempfile, pathlib, re, json
ROOT=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as tmp:
    d=pathlib.Path(tmp)
    subprocess.run(["cc","-O2",str(ROOT/"crop_test.c"),"-o",str(d/"crop")],check=True)
    for profile in ("baseline","high"):
        p=d/(profile+".h264")
        subprocess.run(["ffmpeg","-v","error","-f","lavfi","-i","testsrc2=size=1920x1088:rate=30","-frames:v","4","-c:v","libx264","-profile:v",profile,"-preset","veryfast","-f","h264",str(p)],check=True)
        pieces=re.split(b"(\\x00\\x00(?:\\x00)?\\x01)",p.read_bytes())
        for i in range(2,len(pieces),2):
            if pieces[i] and pieces[i][0]&31==7:
                pieces[i]=subprocess.check_output([str(d/"crop")],input=pieces[i])
        q=d/(profile+"-cropped.h264");q.write_bytes(b"".join(pieces))
        info=json.loads(subprocess.check_output(["ffprobe","-v","error","-count_frames","-show_streams","-of","json",str(q)]))["streams"][0]
        assert (info["width"],info["height"],info["nb_read_frames"])==(1920,1080,"4"),info
        subprocess.run(["ffmpeg","-v","error","-xerror","-i",str(q),"-f","null","-"],check=True)
        print(profile,info["width"],info["height"],info["nb_read_frames"],"decoded frames")
