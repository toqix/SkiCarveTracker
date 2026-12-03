# BMP280 barometric pressure sensor driver (own implementation, Bosch API is discontinued).
add_library(bmp280 STATIC src/bmp280.c)
target_include_directories(bmp280 PUBLIC inc)
