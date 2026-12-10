
file(GLOB PUBLIC_HEADERS 
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/freetype.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftadvanc.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftbbox.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftbdf.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftbitmap.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftbzip2.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftcache.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftchapters.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftcid.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftcolor.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftdriver.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/fterrdef.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/fterrors.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftfntfmt.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftgasp.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftglyph.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftgxval.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftgzip.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftimage.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftincrem.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftlcdfil.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftlist.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftlzw.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftmac.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftmm.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftmodapi.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftmoderr.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftotval.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftoutln.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftparams.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftpfr.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftrender.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftsizes.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftsnames.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftstroke.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftsynth.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftsystem.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/fttrigon.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/fttypes.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ftwinfnt.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/otsvg.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/t1tables.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/ttnameid.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/tttables.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/tttags.h
)

file(GLOB PUBLIC_CONFIG_HEADERS
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/config/ftconfig.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/config/ftheader.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/config/ftstdlib.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/config/integer-types.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/config/mac-support.h
  ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/config/public-macros.h
)

target_compile_definitions(ft2 PUBLIC -DFT2_BUILD_LIBRARY=1)

set(BASE_SRCS
  src/autofit/autofit.c
  src/base/ftbase.c
  src/base/ftbbox.c
  src/base/ftbdf.c
  src/base/ftbitmap.c
  src/base/ftcid.c
  src/base/ftfstype.c
  src/base/ftgasp.c
  src/base/ftglyph.c
  src/base/ftgxval.c
  src/base/ftinit.c
  src/base/ftmm.c
  src/base/ftotval.c
  src/base/ftpatent.c
  src/base/ftpfr.c
  src/base/ftstroke.c
  src/base/ftsynth.c
  src/base/fttype1.c
  src/base/ftwinfnt.c
  src/bdf/bdf.c
  src/bzip2/ftbzip2.c
  src/cache/ftcache.c
  src/cff/cff.c
  src/cid/type1cid.c
  src/gzip/ftgzip.c
  src/lzw/ftlzw.c
  src/pcf/pcf.c
  src/pfr/pfr.c
  src/psaux/psaux.c
  src/pshinter/pshinter.c
  src/psnames/psnames.c
  src/raster/raster.c
  src/sdf/sdf.c
  src/sfnt/sfnt.c
  src/smooth/smooth.c
  src/svg/svg.c
  src/truetype/truetype.c
  src/type1/type1.c
  src/type42/type42.c
  src/winfonts/winfnt.c
)

list(APPEND BASE_SRCS src/base/ftsystem.c)
list(APPEND BASE_SRCS src/base/ftdebug.c)
list(APPEND BASE_SRCS ${CMAKE_SOURCE_DIR}/sinxos/ft2/freetype/config/ftoption.h)

target_sources(ft2 PUBLIC
  ${PUBLIC_HEADERS}
  ${PUBLIC_CONFIG_HEADERS}
  ${BASE_SRCS}
)

target_include_directories(ft2 PUBLIC ${${CMAKE_SOURCE_DIR}}/sinxos/ft2)

# set_target_properties(
#   ft2 PROPERTIES
#     C_VISIBILITY_PRESET hidden)