# TT8 Custom Wi-Fi Repeater

## বর্তমান অবস্থা
এটি একটি প্রাথমিক source-code build package। ESP8266-এর official LwIP NAPT API ব্যবহার করা হয়েছে। এই পরিবেশে Arduino CLI/PlatformIO toolchain ও ESP8266 hardware নেই; তাই এখানে compile, BIN generation বা বাস্তব hardware test করা হয়নি। একে পরীক্ষিত firmware বলা যাবে না।

## Hardware
- NodeMCU ESP8266 30-pin (ESP-12E)
- সাধারণত 4 MB flash; নিজের বোর্ডে নিশ্চিত করতে হবে

## Android দিয়ে Build (GitHub Actions পদ্ধতি)
1. ZIP ফাইল Extract করুন।
2. Android Chrome-এ GitHub খুলে নতুন Public/Private repository তৈরি করুন।
3. Extract করা project-এর সব ফাইল ও `.github/workflows/build.yml` repository-তে upload/commit করুন।
4. GitHub repository-তে Actions tab খুলুন। `Build TT8 ESP8266 firmware` workflow নির্বাচন করে `Run workflow` চাপুন।
5. Build সফল হলে workflow run-এর নিচে `TT8-firmware` Artifact download করুন। ZIP-এর ভিতরে `firmware.bin` থাকবে।
6. Android-এ ESP8266 Loader/Flasher app দিয়ে USB-OTG ও USB-to-Serial সংযোগে BIN flash করুন। App-এর নামভেদে অপশন আলাদা হতে পারে।

Build fail হলে Actions-এর compile log-ই প্রকৃত error দেখাবে; সেই log দিলে সংশোধন করা যাবে।

## Build configuration
- PlatformIO environment: `nodemcuv2`
- Board: NodeMCU 1.0 (ESP-12E Module)
- CPU: 80 MHz
- Flash mode: DIO
- Flash frequency: 40 MHz
- Flash layout: 4 MB / `eagle.flash.4m1m.ld`
- lwIP: v2 Higher Bandwidth (features enabled)
- Upload speed: 115200

`platformio.ini`-তে NAT-সক্ষম lwIP variant নির্দিষ্ট করা আছে। ESP8266 Core-এর `RangeExtender-NAPT` উদাহরণে `ip_napt_init()` ও `ip_napt_enable_no()` API ব্যবহৃত হয়।

## Flashing (শুধু build সফল ও flash chip 4 MB নিশ্চিত হলে)
- Firmware file: `firmware.bin`
- Address: `0x00000`
- Flash mode: DIO
- Flash frequency: 40 MHz
- Flash size: 4 MB
- Baud: 115200 (সমর্থন করলে পরে বাড়ানো যায়)
- Erase: প্রথম ইনস্টলে পুরোনো firmware/config মুছতে Full Erase; আপডেটে সাধারণত প্রয়োজন নেই। Loader app-এর erase আচরণ যাচাই করুন।

এগুলো NodeMCU 4 MB flash-এর সাধারণ single-image Arduino build-এর সেটিংস; তোমার নির্দিষ্ট Loader app ও বোর্ডের flash chip অনুযায়ী যাচাই না করে flash কোরো না।

## Default settings
- AP SSID: TT8
- AP password: tt888888
- Admin username: admin
- Admin password: t8888
- Admin URL: http://192.168.4.1/

## NAT ও বাস্তব সীমাবদ্ধতা
1. AP ও STA একই Wi-Fi radio/channel share করে।
2. Upstream router যদি `192.168.4.0/24` subnet ব্যবহার করে, TT8-এর fixed `192.168.4.1/24` subnet conflict করতে পারে।
3. Client DHCP DNS option `1.1.1.1`; NAT/Internet না থাকলে DNS resolution হবে না।
4. Admin panel HTTP Basic Authentication ব্যবহার করে; এটি encrypted নয়। Production deployment-এর আগে security hardening জরুরি।
5. ESP8266-এর throughput ও simultaneous client সংখ্যা সীমিত; এটি commercial high-throughput router-এর বিকল্প নয়।
6. Firmware এখনো compile বা hardware-test করা হয়নি। Build log ও বাস্তব পরীক্ষার ফল ছাড়া একে production-ready বলা যাবে না।
