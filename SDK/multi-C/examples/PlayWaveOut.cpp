// Minimal Windows host: queues four PCM buffers. The library itself owns no audio device.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#include "SonicPlayback.h"
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <vector>
#include <stdexcept>
struct Device {
 HWAVEOUT wave{}; HANDLE event{};
 struct Block{WAVEHDR hdr{};std::array<int16_t,4800> pcm{};bool prepared=false;};
 std::array<Block,4> blocks{};
 ~Device(){if(wave){waveOutReset(wave);for(auto& b:blocks)if(b.prepared)waveOutUnprepareHeader(wave,&b.hdr,sizeof(b.hdr));waveOutClose(wave);}if(event)CloseHandle(event);}
};
void check(MMRESULT v){if(v!=MMSYSERR_NOERROR)throw std::runtime_error("WaveOut error: "+std::to_string(v));}
int wmain(int argc,wchar_t** argv){try{
 if(argc<2||argc>3){std::cout<<"SapPlay <module.sa> [subsong, zero-based]\n";return 1;}
 std::ifstream f(std::filesystem::path(argv[1]),std::ios::binary|std::ios::ate);auto n=f.tellg();if(!f||n<8||n>64*1024*1024)throw std::runtime_error("Invalid module file");std::vector<char> bytes(static_cast<size_t>(n));f.seekg(0);if(!f.read(bytes.data(),static_cast<std::streamsize>(bytes.size())))throw std::runtime_error("Read failed");
 std::unique_ptr<sap_player,decltype(&sap_close)> p(sap_open_memory(bytes.data(),bytes.size()),sap_close);if(!p)throw std::runtime_error(sap_last_error());
 if(sap_start(p.get(),argc==3?std::stoi(argv[2]):0,48000,2,SAP_PAL|SAP_FILTER)!=SAP_OK)throw std::runtime_error(sap_last_error());
 Device d;d.event=CreateEventW(nullptr,FALSE,FALSE,nullptr);if(!d.event)throw std::runtime_error("CreateEvent failed");WAVEFORMATEX fmt{};fmt.wFormatTag=WAVE_FORMAT_PCM;fmt.nChannels=2;fmt.nSamplesPerSec=48000;fmt.wBitsPerSample=16;fmt.nBlockAlign=4;fmt.nAvgBytesPerSec=192000;
 check(waveOutOpen(&d.wave,WAVE_MAPPER,&fmt,reinterpret_cast<DWORD_PTR>(d.event),0,CALLBACK_EVENT));
 bool eof=false;for(;;){bool pending=false;for(auto& b:d.blocks){if(b.prepared){if(!(b.hdr.dwFlags&WHDR_DONE)){pending=true;continue;}check(waveOutUnprepareHeader(d.wave,&b.hdr,sizeof(b.hdr)));b.prepared=false;}if(eof)continue;int frames=sap_render(p.get(),b.pcm.data(),2400);if(frames<0)throw std::runtime_error(sap_last_error());if(!frames){eof=true;continue;}b.hdr={};b.hdr.lpData=reinterpret_cast<LPSTR>(b.pcm.data());b.hdr.dwBufferLength=static_cast<DWORD>(frames)*4;check(waveOutPrepareHeader(d.wave,&b.hdr,sizeof(b.hdr)));b.prepared=true;check(waveOutWrite(d.wave,&b.hdr,sizeof(b.hdr)));pending=true;}if(eof&&!pending)break;if(WaitForSingleObject(d.event,2000)==WAIT_FAILED)throw std::runtime_error("Audio wait failed");}
 return 0;}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
