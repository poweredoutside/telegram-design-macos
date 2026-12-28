set(proxy_hash 859575ced24c65fadfa189bef8c75611f3f0a149633e553320434625fa84d67a)
set(proxy_url "https://github.com/Flowseal/tg-ws-proxy/releases/download/v1.12.0/TgWsProxy_windows.exe")

if (local_file)
    file(SHA256 "${local_file}" actual_hash)
    if (NOT actual_hash STREQUAL proxy_hash)
        message(FATAL_ERROR "Local TgWsProxy binary does not match the pinned Flowseal release.")
    endif()
    file(COPY_FILE "${local_file}" "${output}" ONLY_IF_DIFFERENT)
else()
    file(DOWNLOAD "${proxy_url}" "${output}.download"
        EXPECTED_HASH "SHA256=${proxy_hash}"
        TLS_VERIFY ON TIMEOUT 180)
    file(RENAME "${output}.download" "${output}")
endif()
