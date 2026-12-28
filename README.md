# Station Deduction PS2 (Homebrew)

مشروع لعبة استنتاج اجتماعي ثنائية الأبعاد لـ **PlayStation 2** (بورت مستقل بأسلوب Among Us) يحتوي على:
- **أصول أصلية آمنة لحقوق النشر** (`assets/sprites/*.png`) بدون أي ملفات مسروقة من اللعبة الرسمية.
- **مؤثرات صوتية مخصصة فقط — بدون موسيقى** (`assets/sfx/*.wav`).
- **أدوار وميكانيكيات كاملة:** Crewmate / Impostor، مهام، قتل مع Cooldown، فتحات تهوية (Vents)، تبليغ وتصويت، وشروط فوز.
- **ذكاء اصطناعي خفيف (AI Bots):** حركة عبر Waypoints وذاكرة قصيرة لتتبع آخر اللاعبين القريبين.
- **لعب أونلاين عبر خادم مجاني مستقل:** ملف `server/server.py` يعمل على **Termux** أو أي VPS مجاني، بدون مكتبات خارجية.
- **بناء سحابي تلقائي عبر GitHub Actions:** ملف `.github/workflows/build-ps2.yml` يترجم كود PS2 إلى ملف `.elf` جاهز تلقائياً عند الرفع إلى GitHub!

## أزرار DualShock 2
- **الأسهم / العصا اليسرى:** الحركة
- **Cross (X):** تنفيذ مهمة / استخدام
- **Square (مربع):** قتل (للخائن فقط)
- **Triangle (مثلث):** تبليغ عن جثة / اجتماع
- **Circle (دائرة):** استخدام فتحة التهوية (للخائن فقط)
- **Start:** بدء المباراة

## التشغيل عبر Termux
```bash
pkg update && pkg install -y unzip python git
unzip among_ps2_project.zip -d ~/among_ps2
cd ~/among_ps2
bash termux/setup_and_run_server.sh
```

## الربط والترجمة عبر GitHub Actions
```bash
cd ~/among_ps2
bash termux/push_to_github.sh https://github.com/USERNAME/REPO.git
```
بعد الرفع ادخل إلى تبويب **Actions** في مستودعك على GitHub لتحميل ملف `station_deduction_ps2.elf`.
