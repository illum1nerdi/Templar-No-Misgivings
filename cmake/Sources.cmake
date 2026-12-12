# Source lists for the ScummVM-derived framework and the Templar platform layer.
# Paths under scummvm/ mirror the upstream ScummVM tree.

set(_common
	archive base64 concatstream config-manager coroutines dbcs-str debug
	engine_data error events file fs gui_options hashmap language localization
	macresman memory memorypool md5 mutex osd_message_queue path platform
	printman punycode random rational rendermode rotationmode str stream
	streamdebug str-base str-enc encodings/singlebyte system textconsole
	text-to-speech tokenizer translation unicode-bidi ustr util xpfloat zip-set
	std/std
	compression/unzip compression/gzio compression/zlib
	formats/ini-file formats/winexe formats/winexe_ne formats/winexe_pe
	formats/iff_container formats/xmlparser formats/formatinfo formats/quicktime formats/cue
)

set(_graphics
	big5 blit/blit blit/blit-alpha blit/blit-fast blit/blit-generic
	blit/blit-scale cursorman dirtyrects font fontman
	fonts/bdf fonts/consolefont fonts/dosfont fonts/freetype fonts/newfont_big
	fonts/newfont fonts/ttf fonts/winfont framelimiter hotspot_renderer korfont managed_surface
	palette pixelformat primitives scaler/downscaler scaler/thumbnail_intern
	screen surface thumbnail transform_struct transform_tools yuv_to_rgb
)

set(_audio
	adlib adlib_ms audiostream chip fmopl mididrv mididrv_ms midiparser
	midiparser_smf midiparser_xmidi midiplayer miles_adlib miles_midi mixer
	mpu401 mt32gm musicplugin null rate timestamp
	decoders/adpcm decoders/g711 decoders/quicktime decoders/raw decoders/voc
	decoders/wave decoders/xan_dpcm
	mods/mod_xm_s3m mods/module mods/module_mod_xm_s3m mods/paula mods/protracker
	softsynth/opl/dbopl softsynth/opl/dosbox softsynth/opl/mame softsynth/opl/nuked
)

set(_image
	bmp png
	codecs/bmp_raw codecs/cinepak codecs/codec codecs/dither codecs/hlz
	codecs/msrle codecs/msrle4 codecs/msvideo1 codecs/qtrle codecs/rpza codecs/smc
	codecs/jyv1 codecs/xan
)

set(_video avi_decoder video_decoder subtitles)

set(_math
	aabb angle cosinetables dct fft frustum glmath line2d line3d matrix3 matrix4
	mdct plane quat ray rdft rect2d sinetables sinewindows vector2d vector3d vector4d
)

set(_engines engine metaengine savestate game achievements obsolete)

set(_gui debugger)

set(_backends
	base-backend
	audiocd/default/default-audiocd
	fs/abstract-fs fs/stdiostream
	saves/savefile saves/default/default-saves
	timer/default/default-timer
	events/default/default-events
	keymapper/action keymapper/hardware-input keymapper/input-watcher
	keymapper/keymap keymapper/keymapper keymapper/standard-actions
	keymapper/virtual-mouse
	log/log
)
if(WIN32)
	list(APPEND _backends fs/windows/windows-fs fs/windows/windows-fs-factory platform/sdl/win32/win32_wrapper)
else()
	list(APPEND _backends fs/posix/posix-fs fs/posix/posix-fs-factory fs/posix/posix-iostream)
endif()

set(SCUMMVM_FRAMEWORK_SOURCES "")
foreach(_mod common graphics audio image video math engines gui backends)
	foreach(_f ${_${_mod}})
		list(APPEND SCUMMVM_FRAMEWORK_SOURCES ${SVM}/${_mod}/${_f}.cpp)
	endforeach()
endforeach()

file(GLOB TEMPLAR_PLATFORM_SOURCES CONFIGURE_DEPENDS
	${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/shims/*.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/platform/*.cpp)
