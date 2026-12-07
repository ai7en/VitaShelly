cmake_minimum_required(VERSION 3.10)

# VitaSDK defines
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
  else()
    message(FATAL_ERROR "Please define VITASDK to point to your SDK path!")
  endif()
endif()

# Project start
project(VitaShell C CXX)
include("${VITASDK}/share/vita.cmake" REQUIRED)
set(VITA_APP_NAME "VitaShelly")
set(VITA_TITLEID  "VITASHLY0")
set(VITA_VERSION  "02.47")

# Flags and includes
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -std=gnu11 -Wall -Os -Wno-unused-variable -Wno-unused-but-set-variable -Wno-format-truncation -fno-lto")
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -std=c++11 -fno-rtti -fno-exceptions")
set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d PARENTAL_LEVEL=1")
set(VITA_MAKE_FSELF_FLAGS "${VITA_MAKE_FSELF_FLAGS} -a 0x2808000000000000")

add_subdirectory(modules/kernel)
add_subdirectory(modules/user)
add_subdirectory(modules/patch)
add_subdirectory(modules/usbdevice)

include_directories(
  modules/kernel
  modules/user
)

link_directories(${CMAKE_CURRENT_BINARY_DIR})

# Builds resources
function(add_resources out_var)
  set(result)
  foreach(ref_f ${ARGN})
    if(IS_ABSOLUTE "${ref_f}")
      set(out_f "${ref_f}.o")
      string(REPLACE "${CMAKE_CURRENT_BINARY_DIR}/" "" in_f "${ref_f}")
      set(work_dir "${CMAKE_CURRENT_BINARY_DIR}")
    else()
      set(out_f "${CMAKE_CURRENT_BINARY_DIR}/${ref_f}.o")
      set(in_f "${ref_f}")
      set(work_dir "${CMAKE_SOURCE_DIR}")
    endif()
    get_filename_component(out_dir ${out_f} DIRECTORY)
    add_custom_command(
      OUTPUT ${out_f}
      COMMAND ${CMAKE_COMMAND} -E make_directory ${out_dir}
      COMMAND ${CMAKE_LINKER} -r -b binary -o ${out_f} ${in_f}
      DEPENDS ${ref_f}
      WORKING_DIRECTORY ${work_dir}
      COMMENT "Building resource ${out_f}"
      VERBATIM
    )
    list(APPEND result ${out_f})
  endforeach()
  set(${out_var} "${result}" PARENT_SCOPE)
endfunction()

file(GLOB res_files RELATIVE
  ${CMAKE_SOURCE_DIR}
  resources/umass.skprx
  resources/glass/*.png
  resources/*.png
  resources/*.txt
  resources/*.bin
)

# Build resources
add_resources(vitashell_res
  ${res_files}
  ${CMAKE_CURRENT_BINARY_DIR}/modules/kernel/kernel.skprx
  ${CMAKE_CURRENT_BINARY_DIR}/modules/user/user.suprx
  ${CMAKE_CURRENT_BINARY_DIR}/modules/patch/patch.skprx
  ${CMAKE_CURRENT_BINARY_DIR}/modules/usbdevice/usbdevice.skprx
)

# Layout padding (see the build workflow): moves the end of the code segment so vita-elf-create has room
set(LAYOUT_PAD 0 CACHE STRING "Bytes of padding in .rodata")
set(layout_pad_src "")
if(LAYOUT_PAD GREATER 0)
  set(layout_pad_src "${CMAKE_CURRENT_BINARY_DIR}/layout_pad.c")
  file(WRITE ${layout_pad_src} "const unsigned char layout_pad[${LAYOUT_PAD}] __attribute__((used)) = { 1 };\n")
endif()

# Main executable
add_executable(VitaShell
  ${vitashell_res}
  ${layout_pad_src}
  main.c
  pfs.c
  main_context.c
  bubble.c
  extract_all.c
  preview.c
  queue.c
  logger.c
  find.c
  reports.c
  webshare.c
  fs_jobs.c
  tai_editor.c
  history.c
  help.c
  qrgen.c
  disc.c
  browser.c
  init.c
  usb.c
  qr.c
  io_process.c
  makezip.c
  package_installer.c
  refresh.c
  network_update.c
  network_download.c
  context_menu.c
  archive.c
  pbp.c
  psarc.c
  photo.c
  audioplayer.c
  file.c
  text.c
  hex.c
  sfo.c
  rif.c
  sqlite3.c
  coredump.c
  settings.c
  adhoc_dialog.c
  property_dialog.c
  uncommon_dialog.c
  message_dialog.c
  netcheck_dialog.c
  ime_dialog.c
  config.c
  theme.c
  glass.c
  cso.c
  cso_process.c
  chd_convert.c
  chd_write.c
  libchdr/src/libchdr_bitstream.c
  libchdr/src/libchdr_cdrom.c
  libchdr/src/libchdr_chd.c
  libchdr/src/libchdr_codec_avhuff.c
  libchdr/src/libchdr_codec_cdfl.c
  libchdr/src/libchdr_codec_cdlz.c
  libchdr/src/libchdr_codec_cdzl.c
  libchdr/src/libchdr_codec_cdzs.c
  libchdr/src/libchdr_codec_flac.c
  libchdr/src/libchdr_codec_huff.c
  libchdr/src/libchdr_codec_lzma.c
  libchdr/src/libchdr_codec_zlib.c
  libchdr/src/libchdr_codec_zstd.c
  libchdr/src/libchdr_flac.c
  libchdr/src/libchdr_huffman.c
  libchdr/deps/lzma-26.02/src/LzmaDec.c
  language.c
  utils.c
  elf.c
  sha1.c
  sha256.c
  md5.c
  minizip/zip.c
  minizip/ioapi.c
  bm.c
  strnatcmp.c
  audio/vita_audio.c
  audio/player.c
  audio/id3.c
  audio/oggplayer.c
  audio/mp3player.c
  audio/mp3xing.c
  audio/lrcparse.c
  libmad/bit.c
  libmad/decoder.c
  libmad/fixed.c
  libmad/frame.c
  libmad/huffman.c
  libmad/layer12.c
  libmad/layer3.c
  libmad/stream.c
  libmad/synth.c
  libmad/timer.c
)

# Smaller code for the big, non-critical sources (also moves the segment layout that vita-elf-create needs room in)
set_source_files_properties(sqlite3.c PROPERTIES COMPILE_FLAGS "-Os")

# libchdr uses the system zlib and zstd
set_property(TARGET VitaShell APPEND PROPERTY COMPILE_DEFINITIONS CHDR_SYSTEM_ZLIB CHDR_SYSTEM_ZSTD)

# Dependencies
add_dependencies(VitaShell vitashell_user_stubs)
add_dependencies(VitaShell kernel.skprx-self)
add_dependencies(VitaShell user.suprx-self)
add_dependencies(VitaShell patch.skprx-self)
add_dependencies(VitaShell usbdevice.skprx-self)

# Libraries
target_link_libraries(VitaShell
  ${CMAKE_CURRENT_BINARY_DIR}/modules/user/libVitaShellUser_stub_weak.a
  ftpvita
  vita2d
  vorbisfile
  vorbis
  ogg
  png
  jpeg
  z
  m
  c
  quirc
  onigmo
  archive
  bz2
  lzma
  crypto
  expat
  taihen_stub
  SceAppMgr_stub
  SceAppUtil_stub
  SceAudio_stub
  SceAudiodec_stub
  SceCamera_stub
  SceCommonDialog_stub
  SceCtrl_stub
  SceDisplay_stub
  SceFios2_stub
  SceGxm_stub
  SceIme_stub
  SceHttp_stub
  SceLibKernel_stub
  SceMtpIfDriver_stub
  SceMusicExport_stub
  SceNet_stub
  SceNetCtl_stub
  SceNpDrm_stub
  SceRegistryMgr_stub
  SceShellSvc_stub
  SceSqlite_stub
  SceSsl_stub
  SceSysmodule_stub
  ScePgf_stub
  ScePhotoExport_stub
  ScePower_stub
  ScePspnetAdhoc_stub
  ScePromoterUtil_stub
  SceTouch_stub
  SceUdcd_stub
  SceUsbstorVStorDriver_stub
  SceVideoExport_stub
  SceVshBridge_stub
  curl
  ssl
  crypto
  zstd
  pthread
)

# Vita artifacts
vita_create_self(eboot.bin VitaShell UNSAFE)
vita_create_vpk(VitaShelly.vpk ${VITA_TITLEID} eboot.bin
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME}
  FILE pkg/sce_sys/icon0.png sce_sys/icon0.png
       pkg/sce_sys/livearea/contents/bg.png sce_sys/livearea/contents/bg.png
       pkg/sce_sys/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
       pkg/sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml
)

# Custom targets
add_custom_target(release
  COMMAND cp eboot.bin ../release/eboot.bin
  COMMAND cp VitaShelly.vpk_param.sfo ../release/param.sfo
  COMMAND cp VitaShelly.vpk ../release/VitaShelly.vpk
  COMMAND cp ../pkg/sce_sys/livearea/contents/template.xml ../release/template.xml
  DEPENDS eboot.bin
  DEPENDS VitaShelly.vpk
  DEPENDS VitaShelly.vpk_param.sfo
)

add_custom_target(send
  COMMAND curl -T eboot.bin ftp://$(PSVITAIP):1337/ux0:/app/${VITA_TITLEID}/
  DEPENDS eboot.bin
)

add_custom_target(copy
  COMMAND cp eboot.bin G:/app/${VITA_TITLEID}/eboot.bin
  DEPENDS eboot.bin
)
