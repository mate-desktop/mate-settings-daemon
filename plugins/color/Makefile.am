NULL =

plugin_LTLIBRARIES = \
	libcolor.la

protocol_src = protocol/wlr-gamma-control-unstable-v1.xml

common_sources =			\
	mate-datetime-source.c		\
	mate-datetime-source.h		\
	msd-color-state.c		\
	msd-color-state.h		\
	msd-gamma.c			\
	msd-gamma.h			\
	msd-gamma-private.h		\
	msd-gamma-x11.c			\
	msd-night-light.c		\
	msd-night-light.h		\
	msd-night-light-common.c	\
	msd-night-light-common.h	\
	msd-night-light-location.c	\
	msd-night-light-location.h	\
	$(NULL)

if BUILD_WAYLAND
generated_protocol_sources =				\
	wlr-gamma-control-unstable-v1-protocol.c	\
	wlr-gamma-control-unstable-v1-client-protocol.h

common_sources += msd-gamma-wayland.c $(generated_protocol_sources)

BUILT_SOURCES = $(generated_protocol_sources)
CLEANFILES = $(generated_protocol_sources)

wlr-gamma-control-unstable-v1-client-protocol.h: $(protocol_src)
	$(AM_V_GEN) $(WAYLAND_SCANNER) client-header $< $@

wlr-gamma-control-unstable-v1-protocol.c: $(protocol_src)
	$(AM_V_GEN) $(WAYLAND_SCANNER) private-code $< $@
endif

color_cppflags =						\
	-I$(top_srcdir)/mate-settings-daemon			\
	-I$(builddir)						\
	-DMATE_SETTINGS_LOCALEDIR=\""$(datadir)/locale"\"	\
	$(AM_CPPFLAGS)

color_cflags =				\
	$(SETTINGS_PLUGIN_CFLAGS)	\
	$(XCB_RANDR_CFLAGS)		\
	$(WAYLAND_CLIENT_CFLAGS)	\
	$(AM_CFLAGS)			\
	$(WARN_CFLAGS)

color_libs =				\
	$(SETTINGS_PLUGIN_LIBS)		\
	$(XCB_RANDR_LIBS)		\
	$(WAYLAND_CLIENT_LIBS)		\
	-lm

libcolor_la_SOURCES =			\
	$(common_sources)		\
	msd-color-manager.c		\
	msd-color-manager.h		\
	msd-color-plugin.c		\
	msd-color-plugin.h		\
	$(NULL)

libcolor_la_CPPFLAGS = $(color_cppflags)
libcolor_la_CFLAGS = $(color_cflags)
libcolor_la_LDFLAGS = $(MSD_PLUGIN_LDFLAGS)
libcolor_la_LIBADD = $(color_libs)

check_PROGRAMS = test-night-light
TESTS = test-night-light

test_night_light_SOURCES = 		\
	$(common_sources)		\
	test-night-light.c		\
	$(NULL)
test_night_light_CPPFLAGS =				\
	$(color_cppflags)				\
	-DTEST_SCHEMA_DIR=\""$(abs_builddir)"\"
test_night_light_CFLAGS = $(color_cflags)
test_night_light_LDADD = $(color_libs)

# the tests compile the schema next to them
check_DATA = gschemas.compiled
gschemas.compiled: $(top_builddir)/data/org.mate.SettingsDaemon.plugins.color.gschema.xml
	$(AM_V_GEN) cp $< $(builddir)/ && $(GLIB_COMPILE_SCHEMAS) $(builddir)

# MATE has no GeoClue agent, so GeoClue has to be told to let us in
geocluedir = $(sysconfdir)/geoclue/conf.d
dist_geoclue_DATA = data/mate-settings-daemon.conf

plugin_in_files =			\
	color.mate-settings-plugin.desktop.in

plugin_DATA = $(plugin_in_files:.mate-settings-plugin.desktop.in=.mate-settings-plugin)

EXTRA_DIST =				\
	$(plugin_in_files)		\
	$(protocol_src)			\
	msd-gamma-wayland.c

DISTCLEANFILES =			\
	$(plugin_DATA)			\
	gschemas.compiled		\
	org.mate.SettingsDaemon.plugins.color.gschema.xml

$(plugin_DATA): $(plugin_in_files)
	$(AM_V_GEN) $(MSGFMT) --desktop --template $< -d $(top_srcdir)/po -o $@

-include $(top_srcdir)/git.mk
