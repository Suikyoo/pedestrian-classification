set(srcs
    "main.c"
    "config_store.c"
    "timesync.c"
    "mqtt_link.c"
    "cmd.c"
    "camera.c"
    "stream.c"
    "audio.c"
    "led.c"
    "status.c"
    "detect.cpp"
    "event.c"
    "netcfg_store.c"
    "provision.c"
    "dns_catchall.c"
    "prov_button.c")

# Exactly one network backend implements net.h.
if(CONFIG_NET_BACKEND_WIFI)
    list(APPEND srcs "net_wifi.c")
endif()

idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS "."
                       EMBED_TXTFILES "assets/portal.html"
                       REQUIRES core driver esp_wifi esp_netif esp_event esp_timer
                                nvs_flash mqtt mbedtls lwip efuse esp_partition
                                esp_http_server json
                       EMBED_FILES "assets/alert.raw")
