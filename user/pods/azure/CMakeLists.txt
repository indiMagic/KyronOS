cmake_minimum_required(VERSION 3.22)
project(azure_pod C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../../..)
set(MBED ${ROOT}/third_party/mbedtls)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

# The root certificate, and this board's certificate and key (kept outside the repository).
set(certs_c ${CMAKE_CURRENT_BINARY_DIR}/azure_certs.c)
add_custom_command(OUTPUT ${certs_c}
    COMMAND ${Python3_EXECUTABLE} ${ROOT}/tools/azure-certs.py ${certs_c}
    DEPENDS ${ROOT}/tools/azure-certs.py ${ROOT}/third_party/certs/DigiCertGlobalRootG2.pem
    VERBATIM)

set(mbedtls_sources
    aes asn1parse asn1write base64 bignum bignum_core bignum_mod bignum_mod_raw cipher cipher_wrap
    constant_time ctr_drbg ecdh ecdsa ecp ecp_curves entropy error gcm hmac_drbg md oid pem pk
    pk_ecc pk_wrap pkparse platform platform_util rsa rsa_alt_helpers sha256 sha512
    ssl_ciphersuites ssl_client ssl_debug_helpers_generated ssl_msg ssl_tls ssl_tls12_client
    x509 x509_crt)
set(mbedtls_files "")
foreach(f ${mbedtls_sources})
    list(APPEND mbedtls_files ${MBED}/library/${f}.c)
endforeach()

include(${CMAKE_CURRENT_SOURCE_DIR}/../../sdk/pod.cmake)
embrin_add_pod(azure NAME "Azure" PLACE 130 ICON icon.png STACK 24576 HEAP 163840
    SOURCES src/main.c src/tls.c src/mqtt.c ${certs_c} ${mbedtls_files})
target_include_directories(azure PRIVATE src ${MBED}/include ${MBED}/library)
target_compile_definitions(azure PRIVATE MBEDTLS_CONFIG_FILE="azure_mbedtls_config.h")
set_source_files_properties(${mbedtls_files} PROPERTIES COMPILE_OPTIONS "-Os;-w")
