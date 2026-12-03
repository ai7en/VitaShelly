cp build/eboot.bin release/eboot.bin
cp build/VitaShelly.vpk release/VitaShelly.vpk
cp build/VitaShelly.vpk_param.sfo release/param.sfo
cp pkg/sce_sys/livearea/contents/bg.png release/bg.png
cp pkg/sce_sys/livearea/contents/startup.png release/startup.png
cp pkg/sce_sys/livearea/contents/template.xml release/template.xml
cp pkg/sce_sys/icon0.png release/icon0.png
echo -n -e \\x00\\x10\\x02\\x00 > release/version.bin
