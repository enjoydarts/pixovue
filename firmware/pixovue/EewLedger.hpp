#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include "EewState.hpp"
#include "EewNotification.hpp"

namespace pixovue::eew {
constexpr uint32_t LedgerMagic=0x4557454Cu; // EWEL
constexpr uint16_t LedgerVersion=1;
constexpr size_t LedgerCapacity=32;
#pragma pack(push,1)
struct LedgerRecord { char eventId[41]{}; uint64_t serial=0; int64_t reportEpoch=0,expiresEpoch=0; uint8_t kind=0,delivery=0,canceled=0,target=0,intensityRank=0,reserved=0; };
struct LedgerImage { uint32_t magic=LedgerMagic; uint16_t version=LedgerVersion,count=0; uint32_t crc=0; std::array<LedgerRecord,LedgerCapacity> records{}; };
#pragma pack(pop)
inline uint32_t ledgerCrc32(const uint8_t* p,size_t n){uint32_t c=0xFFFFFFFFu;for(size_t i=0;i<n;++i){c^=p[i];for(int b=0;b<8;++b)c=(c>>1)^(0xEDB88320u&-(c&1u));}return ~c;}
inline int ledgerTargetRank(uint8_t target){return target==static_cast<uint8_t>(Target::In)?2:target==static_cast<uint8_t>(Target::Unknown)?1:0;}
inline void sealLedger(LedgerImage& image){image.magic=LedgerMagic;image.version=LedgerVersion;image.crc=0;image.crc=ledgerCrc32(reinterpret_cast<const uint8_t*>(&image),sizeof(image));}
inline bool validLedger(const LedgerImage& image){if(image.magic!=LedgerMagic||image.version!=LedgerVersion||image.count>LedgerCapacity)return false;LedgerImage copy=image;auto expected=copy.crc;copy.crc=0;return ledgerCrc32(reinterpret_cast<const uint8_t*>(&copy),sizeof(copy))==expected;}
inline bool recordExpired(const LedgerRecord& r,int64_t trustedNow){return trustedNow<=0||trustedNow>r.expiresEpoch;}
// The persisted version also protects the display when a restarted device
// receives an old telegram after its trusted UTC clock has moved backwards.
inline bool olderPersistedVersion(const LedgerImage& image,const char* id,Kind kind,
                                  uint64_t serial,int64_t reportedAt,int64_t trustedNow){
 if(!validLedger(image)||!id||reportedAt<=0||trustedNow<=0)return false;
 for(size_t i=0;i<image.count;++i){
  const auto& record=image.records[i];
  if(std::strncmp(record.eventId,id,sizeof(record.eventId))||record.kind!=static_cast<uint8_t>(kind)||recordExpired(record,trustedNow))continue;
  if(record.canceled)return reportedAt<=record.reportEpoch;
  return serial<record.serial||reportedAt<record.reportEpoch;
 }
 return false;
}
inline bool suppressesReplay(const LedgerImage& image,const char* id,Kind kind,uint64_t serial,int64_t trustedNow,Target target=Target::Unknown,int rank=-1,int64_t reportEpoch=0){if(!validLedger(image)||!id)return false;for(size_t n=0;n<image.count;++n){const auto& r=image.records[n];if(std::strncmp(r.eventId,id,sizeof(r.eventId))!=0||r.kind!=static_cast<uint8_t>(kind)||recordExpired(r,trustedNow))continue;if(r.canceled)return reportEpoch>0?reportEpoch<=r.reportEpoch:serial<=r.serial;if(static_cast<Delivery>(r.delivery)==Delivery::Failed&&trustedNow>=r.reportEpoch&&trustedNow-r.reportEpoch<=16)return false;if(reportEpoch>0&&reportEpoch<r.reportEpoch)return true;const bool escalation=kind==Kind::Warning?(r.target!=static_cast<uint8_t>(Target::In)&&target==Target::In):rank>r.intensityRank;if(serial<r.serial)return true;if(serial==r.serial)return !escalation;if(reportEpoch>0&&reportEpoch==r.reportEpoch&&!escalation)return true;if(kind==Kind::Warning)return r.target==static_cast<uint8_t>(Target::In)||target!=Target::In;return rank<=r.intensityRank;}return false;}
inline bool upsertLedger(LedgerImage& image,const LedgerRecord& record,int64_t trustedNow){
 if(image.magic!=LedgerMagic||image.version!=LedgerVersion||image.count>LedgerCapacity)return false;
 for(size_t n=0;n<image.count;++n){
  auto& r=image.records[n];
  if(recordExpired(r,trustedNow)){
   if(n+1<image.count)std::memmove(&image.records[n],&image.records[n+1],(image.count-n-1)*sizeof(LedgerRecord));
   --image.count;--n;continue;
  }
  if(std::strncmp(r.eventId,record.eventId,sizeof(r.eventId))!=0||r.kind!=record.kind)continue;
  if(record.canceled){
   // Packed 64-bit fields can be unaligned. Compare by value without binding references.
   LedgerRecord tombstone=record;
   if(r.reportEpoch>record.reportEpoch)tombstone.reportEpoch=r.reportEpoch;
   if(r.serial>record.serial)tombstone.serial=r.serial;
   if(r.expiresEpoch>record.expiresEpoch)tombstone.expiresEpoch=r.expiresEpoch;
   r=tombstone;sealLedger(image);return true;
  }
  if(record.reportEpoch<r.reportEpoch||(r.canceled&&record.reportEpoch<=r.reportEpoch))return false;
  if(record.reportEpoch==r.reportEpoch&&record.serial==r.serial){
   const bool targetRegressed=record.kind==static_cast<uint8_t>(Kind::Warning)&&ledgerTargetRank(record.target)<ledgerTargetRank(r.target);
   const bool intensityRegressed=record.kind!=static_cast<uint8_t>(Kind::Warning)&&record.intensityRank<r.intensityRank;
   if(targetRegressed||intensityRegressed)return false;
  }
  r=record;sealLedger(image);return true;
 }
 if(image.count>=LedgerCapacity)return false;
 image.records[image.count++]=record;sealLedger(image);return true;
}
inline bool reserveNotification(LedgerImage& image,const char* id,Kind kind,uint64_t serial,int64_t reportedAt,int64_t trustedNow,uint32_t ttlSeconds=1800,Target target=Target::Unknown,int rank=-1){
 if(!id||std::strlen(id)>40||reportedAt<=0||trustedNow<=0)return false;
 LedgerRecord r{};std::strncpy(r.eventId,id,sizeof(r.eventId)-1);r.kind=static_cast<uint8_t>(kind);r.serial=serial;r.reportEpoch=reportedAt;r.expiresEpoch=trustedNow+ttlSeconds;r.delivery=static_cast<uint8_t>(Delivery::Requested);r.target=static_cast<uint8_t>(target);r.intensityRank=rank<0?0:static_cast<uint8_t>(rank);return upsertLedger(image,r,trustedNow);
}
inline bool markNotificationStarted(LedgerImage& image,const char* id,Kind kind,uint64_t serial,int64_t trustedNow){
 if(!validLedger(image)||!id)return false;
 for(size_t n=0;n<image.count;++n){auto& r=image.records[n];if(std::strncmp(r.eventId,id,sizeof(r.eventId))==0&&r.kind==static_cast<uint8_t>(kind)&&r.serial==serial&&!recordExpired(r,trustedNow)){r.delivery=static_cast<uint8_t>(Delivery::Started);sealLedger(image);return true;}}
 return false;
}
inline bool cancelLedgerEvent(LedgerImage& image,const char* id,Kind kind,uint64_t serial,int64_t reportedAt,int64_t trustedNow,uint32_t ttlSeconds=1800){
 if(!id||std::strlen(id)>40||reportedAt<=0||trustedNow<=0)return false;
 LedgerRecord r{};std::strncpy(r.eventId,id,sizeof(r.eventId)-1);r.kind=static_cast<uint8_t>(kind);r.serial=serial;r.reportEpoch=reportedAt;r.expiresEpoch=trustedNow+ttlSeconds;r.delivery=static_cast<uint8_t>(Delivery::Canceled);r.canceled=1;return upsertLedger(image,r,trustedNow);
}
}
