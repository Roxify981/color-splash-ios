#!/usr/bin/env python3
"""Original shell argv fixture only; no real macOS SDK, FFmpeg, link or game."""
import os,pathlib,subprocess,tempfile,unittest
root=pathlib.Path(__file__).resolve().parents[1]
script=root/'packaging/build-ios-ffmpeg.sh'
class ConfigureArgv(unittest.TestCase):
    def test_optional_asm_flag_and_exact_device_args(self):
        with tempfile.TemporaryDirectory(prefix='qa public ffmpeg ') as d:
            p=pathlib.Path(d).resolve();tools=p/'mock tools';tools.mkdir();support=p/'generic support';checker=support/'Runtime/cmake/check_ios_archive.py';checker.parent.mkdir(parents=True);checker.write_text("import sys\nassert len(sys.argv)==4 and sys.argv[1].endswith(('/libavcodec.a','/libavutil.a')) and sys.argv[2:]==['--deployment','15.0']\n")
            src=p/'synthetic FFmpeg source';src.mkdir();(src/'RELEASE').write_text('9.0.3\n')
            def executable(path,body):path.write_text(body);path.chmod(0o700)
            executable(tools/'uname','#!/bin/sh\n[ "$1" = -s ] && printf "Darwin\\n"\n')
            executable(tools/'xcrun','#!/bin/sh\n[ "$1" = --sdk ] && [ "$2" = iphoneos ] || exit 1\ncase "$3" in --show-sdk-path) printf "/synthetic Xcode iPhoneOS.sdk\\n";; --find) printf "/synthetic Xcode tools/%s\\n" "$4";; *) exit 1;; esac\n')
            executable(tools/'make','#!/bin/sh\nprintf "%s\\n" "$*" >> "$QA_MAKE_LOG"\n')
            executable(src/'configure','#!/bin/sh\nprintf "%s\\n" "$@" > "$QA_ARGS_LOG"\n')
            required={'--enable-cross-compile','--target-os=darwin','--arch=aarch64','--enable-static','--disable-shared','--enable-pic','--disable-autodetect','--disable-programs','--disable-doc','--disable-debug','--disable-network','--disable-avdevice','--disable-avfilter','--disable-avformat','--disable-swscale','--disable-swresample','--disable-everything','--enable-decoder=h264,webp,aac','--disable-hwaccels','--disable-gpl','--disable-nonfree'}
            for flag in ('0','1'):
                out=p/f'public output {flag}';args=p/f'argv-{flag}';make=p/f'make-{flag}'
                env=os.environ.copy();env.update(PATH=str(tools)+':'+env['PATH'],QA_ARGS_LOG=str(args),QA_MAKE_LOG=str(make),CS_FFMPEG_DISABLE_ASM=flag,CS_IOS_DEPLOYMENT_TARGET='15.0',CS_IOS_BUILD_JOBS='3',BASH_COMPAT='3.2')
                done=subprocess.run(['/bin/bash',str(script),str(support),str(src),str(out)],env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
                self.assertEqual(done.returncode,0,done.stderr);argv=args.read_text().splitlines()
                expected=required|{f'--prefix={out}/install',f'--cc={out}/device-clang',f'--ld={out}/device-clang','--ar=/synthetic Xcode tools/ar','--ranlib=/synthetic Xcode tools/ranlib','--nm=/synthetic Xcode tools/nm','--strip=/synthetic Xcode tools/strip'}
                if flag=='1':expected.add('--disable-asm')
                self.assertEqual(set(argv),expected);self.assertEqual(len(argv),len(expected));self.assertEqual(make.read_text().splitlines(),['-j 3','install'])
                wrapper=(out/'device-clang').read_text();self.assertIn('arm64-apple-ios15.0',wrapper);self.assertIn('-isysroot',wrapper)
if __name__=='__main__':unittest.main()
