cmake_minimum_required(VERSION 3.10)
project(sehir_ici_ulasim_agi C)

set(CMAKE_C_STANDARD 99)

add_executable(sehir_ici_ulasim_agi main.c)

# Program veri dosyalarını çalışma klasöründen okur; derleme klasörüne kopyala.
configure_file(duraklar.txt duraklar.txt COPYONLY)
configure_file(baglantilar.txt baglantilar.txt COPYONLY)
