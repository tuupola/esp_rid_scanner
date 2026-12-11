idf_component_register(
  SRCS "main.c" "ble_util.c" "rid_util.c"
  INCLUDE_DIRS "."
  PRIV_REQUIRES bt nvs_flash librid
)
