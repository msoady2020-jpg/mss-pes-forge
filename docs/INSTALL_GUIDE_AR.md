# دليل التثبيت والبناء (Windows)

> ملاحظة: البناء على Windows لم يُختبر بعد في هذه البيئة. ما تم اختباره هو بناء النواة (mss_core) والاختبارات وسطر الأوامر على Linux، وبناء واجهة Qt وتشغيلها بدون عرض ثلاثي الأبعاد. الخطوات أدناه مكتوبة لتنفيذها على جهازك.

## 1) المتطلبات
- Windows 10 أو 11 (64 بت).
- Visual Studio 2022 (مكون "Desktop development with C++") أو Build Tools.
- CMake 3.24 أو أحدث.
- Qt 6.8 (مكونات: Widgets وOpenGLWidgets). يُفضل تثبيته عبر Qt Online Installer مع مكون MSVC 2022 64-bit.
- SQLite3 (يُستخدم من النظام أو عبر vcpkg).
- اختياري: Blender (لواجهة Python لاحقًا)، ONNX Runtime، OpenCV (غير مفعّلة حاليًا).

## 2) بناء النواة والاختبارات (بدون Qt)
افتح "Developer PowerShell for VS 2022" ونفذ:

```powershell
cd C:\path\to\MSS_PES_FORGE
cmake -S . -B build -DMSS_BUILD_UI=OFF
cmake --build build --config Release
.\build\tests\Release\mss_tests.exe
```

يجب أن تظهر نتيجة `165 checks passed, 0 failed` (أو عدد أحدث إن أُضيفت اختبارات).

## 3) بناء واجهة Qt
```powershell
cmake -S . -B build_ui -DCMAKE_PREFIX_PATH=C:\Qt\6.8.3\msvc2022_64
cmake --build build_ui --config Release
```

إذا ظهرت رسالة `Qt6 NOT found — UI skipped` فالبناء لم يشمل الواجهة. تأكد من مسار `CMAKE_PREFIX_PATH`.

## 4) تشغيل الواجهة
```powershell
.\build_ui\src\ui\Release\mss_forge.exe
```

لتوليد لقطات لكل قسم (للتحقق): `mss_forge.exe --shots C:\temp\shots`.

## 5) سطر الأوامر
```powershell
.\build\src\cli\Release\mss_cli.exe cpk-list "D:\PES17_TEST_COPY\DT10.cpk"
```

## 6) ملاحظات مهمة
- لا تشغّل أي شيء على ملفات اللعبة الأصلية. استخدم نسخة منفصلة.
- إذا فشل OpenGL بسبب تعريف GPU قديم، حدّث تعريف الكرت أو شغّل الواجهة على وضع Low Resource من الإعدادات.
