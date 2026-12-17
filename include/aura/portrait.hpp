// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace aura {
constexpr size_t kPortraitBytes = 2068;
constexpr size_t kPortraitSide = 32;
struct Portrait {
    uint16_t pixels[kPortraitSide * kPortraitSide];
    uint8_t set;
};

// Canonical manifest keys are lowercase ASCII. Never accept a path component
// or a truncated prefix as the identity of a different player.
inline bool ValidPortraitUid(const char* uid8) {
    if (!uid8) return false;
    for (unsigned i=0;i<8;++i) {
        const unsigned char c=uid8[i];
        if (!((c>='a'&&c<='z')||(c>='0'&&c<='9'))) return false;
    }
    return uid8[8]==0;
}
inline uint32_t PortraitCrc32(const uint8_t* bytes, size_t count) {
    uint32_t crc=0xffffffffu;
    for (size_t i=0;i<count;++i) {
        crc ^= bytes[i];
        for (unsigned bit=0;bit<8;++bit)
            crc=(crc>>1)^((crc&1)?0xedb88320u:0u);
    }
    return ~crc;
}

// ALP1 is row-major little-endian DS RGB555. Leave the caller's previous
// pixels untouched on failure. Only display the result when this returns true.
inline bool DecodePortrait(const uint8_t* data, size_t size, const char* uid8,
                           uint8_t avatar, Portrait& out) {
    if (!data || size!=kPortraitBytes || !ValidPortraitUid(uid8) ||
        memcmp(data,"ALP1",4)!=0 || memcmp(data+4,uid8,8)!=0 ||
        avatar>11 || data[12]!=avatar || (data[13]>9 && data[13]!=255) ||
        data[14]!=0 || data[15]!=0) return false;
    const auto* tag=data+kPortraitBytes-4;
    const uint32_t crc=tag[0] | uint32_t(tag[1])<<8 | uint32_t(tag[2])<<16 | uint32_t(tag[3])<<24;
    if (PortraitCrc32(data,kPortraitBytes-4)!=crc) return false;
    for (size_t i=17;i<kPortraitBytes-4;i+=2)
        if (!(data[i]&0x80u)) return false;
    for (size_t i=0;i<kPortraitSide*kPortraitSide;++i)
        out.pixels[i]=uint16_t(data[16+i*2] | uint16_t(data[17+i*2])<<8);
    out.set=data[13];
    return true;
}

inline bool LoadPortrait(const char* path, const char* uid8, uint8_t avatar, Portrait& out) {
    if (!path || !ValidPortraitUid(uid8) || avatar>11) return false;
    FILE* file=fopen(path,"rb");
    if (!file) return false;
    uint8_t bytes[kPortraitBytes];
    const bool exact=fread(bytes,1,sizeof(bytes),file)==sizeof(bytes) &&
                     fgetc(file)==EOF && !ferror(file);
    return fclose(file)==0 && exact && DecodePortrait(bytes,sizeof(bytes),uid8,avatar,out);
}
} // namespace aura
