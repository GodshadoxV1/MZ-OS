SOURCES_apps += $(addprefix $(PATH_apps)/led/,$(addsuffix :-test, \
  app.cpp \
  controller.cpp \
  engine.cpp \
))

$(call depends_on_transparent_themed_image,apps,$(PATH_apps)/led/app.cpp,$(PATH_apps)/icons/light/led_light_icon.png,$(PATH_apps)/icons/dark/led_dark_icon.png,:-test)

$(call i18n_for_locale,led/i18n/base,universal)
