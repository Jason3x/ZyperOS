CHECKS += check-update
#| System Update end to end: two fake releases packed and signed with a throwaway key, check,
#| download, a cut download resumed, refused lists and packs, the boot switch and its step back,
#| and a system's closed files fetched and checked before the switch, a wrong or missing one
#| stopping it with nothing switched (skips without OpenSSL 3, libcurl or zlib)
