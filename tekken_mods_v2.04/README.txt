تيكن مودز v2.05 (الإضافة v2.25، المثبّت TABX00011 v02.07)
=======================================================

ما الجديد في v2.05 (تحديث الإضافة v2.25)
----------------------------------------
- إصلاح: شاشة "Type a combo" ما كانت تتنقّل أصلاً. فوق/تحت كانوا مربوطين بتغيير مجموعة الحروف،
  وما كان في شي يحرّك مؤشّر الصفوف، فالتظليل يقعد على الصف الأول للأبد وصفوف Plays و Save و Back
  ما ينوصل لها. هذا سبب إن إكس يبان ميّت: على كومبو صحيح هو يفتح صفحة السلوط صح، بس ما كان في
  طريقة تشوفها، وعلى كومبو فاضي أو غلط هو بس يطلع تنبيه. الحين الشاشة تشتغل زي أي قائمة ثانية.
  - فوق/تحت يحرّكون المؤشّر على خمس صفوف: Text و Pick و Plays و Save و Back.
  - L1 / R1 يغيّرون مجموعة الحروف (حروف، أزرار، مسافة + ~). هذا التغيير الوحيد بالتحكم:
    المجموعة كانت على فوق/تحت، وهذا اللي خلى المؤشّر بلا شغلة.
  - يمين / يسار لسا يختارون الحرف داخل المجموعة؛ والمربع يضيفه، والمثلث يمسحه.
  - إكس يفحص الكومبو ويفتح صفحة السلوط من أي صف، فالحفظ ما صار يتعلّق بمكان المؤشّر.
    وإكس على صف Back يطلع بلا كتابة، نفس الدائرة.
  - صف Plays يعرض سبب الرفض مكانه لما النص غلط، والعنوان يزيد "- fix it" عشان الرفض يشرح
    نفسه على الشاشة مو بس في تنبيه.
  - الشاشة صارت 5 صفوف بدل 8: صف واحد لكل شي تسويه، بدل ثلاث صفوف تعيد كلام البيكر
    ("Group"، "Pick"، "Square adds") واليد أصلاً تعرضه.
- الاختبارات: test_v223.c صار من 332 إلى 351 فحص. المجموعة الجديدة L تثبت إن المؤشّر يمشي الصفوف
  الخمسة بالاتجاهين ويوقف عند الأطراف، والتظليل المرسوم يتبعه، والكتابة تشتغل من صف غير Pick،
  وفوق/تحت ما عادوا يسرقون تغيير المجموعة، وصف Back يطلع. على الكود القديم الاختبار ما يفشل بس،
  بل يعلّق: تحت ما يغيّر المجموعة أبداً فمساعد الكتابة يلف. و test_v219.c (2395 فحص) لسا ينجح.
  والاثنين نظيفين تحت ASan+UBSan.
- البناء: الإضافة v2.25 (g_pluginVersion 0x00000225)، المثبّت VERSION 02.07 (TABX00011)، ويضم prx v2.25 مرة واحدة.
- ما تم اختباره على PS4: كل شي في هذا الإصدار.

ما الجديد في v2.05 (الإضافة v2.23)
----------------------------------
- إضافة: "Type a combo" بأدوات الكومبو — تكتب الكومبو بنوتيشن تيكن بدل ما تدوس على القوائم خطوة خطوة.
  - الأزرار مرقّمة زي ما اللاعبين يرقّموها: 1 مربع، 2 مثلث، 3 إكس، 4 دائرة، 5 L1، 6 R1، 7 L2، 8 R2.
  - الاتجاهات: n f b u d والأربع أقطار، وممكن تكتبها d/f أو df أو f/d أو fd — كلها نفس الأشي.
  - علامة + تجمع كلمات على نفس الفريم: d/f+2 = تحت-يمين + مثلث، و 1+2 = مربع + مثلث،
    و 1+2+3 = ثلاث أزرار مرة وحدة. يعني صار ممكن تضغط أكثر من زر بنفس اللحظة (المصنع القديم ما كان يقدر).
  - الفاصلة , تخلّي الفجوة الافتراضية (0.20 ثانية)، والتلدة ~ تعني متتالٍ بدون فريم فاصل.
  - اتجاه لحاله (f أو d/f) = خطوة مشي؛ و n لحالها = خطوة فاضية (تزيد فجوة بس).
  - أمثلة: d/f+2,1+2,3  /  f,f+2  /  u/f,n,4  /  b+1~3  /  d/b+4,1+2,7
  - الشاشة ترفض اللي اليد ما تقدر عليه، وكل حالة تقول سببها: d/u أو f/b بنفس الضغطة،
    n مع زر، ناقص + بين الأزرار (12 بدل 1+2)، + بالآخر بلا شي بعدها، فاصلة بمكان غلط.
    وما بينكتب أي شي على القرص لما يكون في خطأ.
- شاشة النوتيشن تعرض: النص اللي كتبته، ومجموعة الحروف المختارة، وشكل الكومبو وقت التشغيل، وعدد الضغطات.
  وإذا الكومبو فيه خطأ، تطلعلك المشكلة وما بيظهر خيار الحفظ.
- اليد هي الإدخال الوحيد على PS4، فالحروف بتنختار من ثلاث مجموعات (حروف و , / — أرقام 1 إلى 8 — مسافة + ~):
  فوق/تحت يحرّكون المؤشّر بين الصفوف، L1/R1 يغيّرون المجموعة، يسار/يمين يختار الحرف داخل المجموعة،
  مربع يضيفه، مثلث يمسح آخر حرف، إكس يفحص ويحفظ (صفحة السلوت) من أي صف، ودائرة يطلع بدون ما يكتب شي.
  صف Back إذا دست عليه إكس يطلع زي الدائرة.
- بدون تغيير على الملفات القديمة: النوتيشن يبني نفس الخطوات اللي يبنيها المصنع من نفس الضغطات،
  ويكتب نفس صيغة السلوت (MACRO_VER 1). التسجيلات وتعديل التوقيت والسلوتات 1-10 ما تغيّرت،
  فالكومبوهات المحفوظة قبل v2.05 تشتغل زي ما هي وتنعدّل من أي صفحة.
- البناء: الإضافة v2.23 (g_pluginVersion 0x00000223)، المثبّت VERSION 02.05 (TABX00011)، ويضم prx v2.23 مرة واحدة.
- بدون تغيير: عدّ ضغطات السلوت 10، الكتابة المؤجلة للإعدادات، إصلاح sce_module (v2.04)، إصلاح صورة الإقلاع،
  اليد الأولى فقط، السلوتات 1-10، صانع الكومبو، تعديل التوقيت، فجوة 0.00، اختصارات عصا اليمين، سرعة اللعبة،
  الصحة، الأوفرلاي، صيغ الملفات.
- اختبارات الهوست: test_v223.c (جديد، 230 فحص: القواعد، كل خطأ، رجوع الصيغة، الكتابة باليد،
  المعاينة الحيّة، مسار الحفظ، تطابق المصنع، الحدود، الشاشات القديمة) و test_v219.c (2395 فحص) كلها ناجحة.
- ما تم اختباره على PS4: كل شي في هذا الإصدار.

تيكن مودز v2.04 (الإضافة v2.22، المثبّت TABX00011 v02.04)
=======================================================

ما الجديد في v2.04
------------------
- إصلاح: السلوت 10 ("10 Hit Combo 1") كان يقول 10 ضغطات، والحقيقة 12 ضغطة.
  - الضغطة الأولى = مربع + أسهم تحت + يمين (3 أزرار مرة وحدة)، فالعدّ الصحيح 12.
  - صار الرقم يُحسب من الخطوات نفسها، فيتفق مع نفس الكومبو إذا حفظته من صفحة تعديل التوقيت.
  - الكومبو الموجود عندك على الجهاز ما بينحذف: البذرة تكتب فقط إذا ما كان في ملف slot10.bin.
- تغيير: الإعدادات تنكتب مرة وحدة عند إغلاق القائمة، بدل ما تنكتب مع كل ضغطة سهم.
  - combo_slot.cfg و overlay.cfg و stick_slots.cfg صارت تنكتب بكتابة واحدة لكل جلسة قائمة.
  - وإذا ما سكّرت القائمة نهائياً، تنكتب عند إطفاء الإضافة (plugin unload)، فما بتضيع أي إعداد.
  - القيم اللي تشوفها بالقائمة والإشعارات وسلوك التشغيل ما تغيّرت.
- إصلاح: المثبّت ما بعد يخلّي صورة الإقلاع عالقة فوق شاشة النتيجة.
  - صار يخفي شاشة الإقلاع (HideSplashScreen) فوراً بعد تهيئة الشاشة، فتشوف OK/FAILED مباشرة.
- إصلاح: plugin_load صار آمن إذا اننادى مرتين (idempotent).
  - إعادة تحميل الإضافة من GoldHEN ما تعيد تركيب الهوكات ولا تسرّب الذاكرة.
- إضافة: الإضافة تفحص نتيجة sys_dynlib_load_prx وتطبع الكود الست عشري ومعنى errno، بدل ما تتجاهل الفشل.
- إضافة: Makefile المثبّت يتحقق من شكل TITLE_ID و CONTENT_ID قبل التغليف، فيمسك خطأ التثبيت 0x80990055 وقت البناء.
- البناء: الإضافة v2.22 (g_pluginVersion 0x00000222)، المثبّت VERSION 02.04 (TABX00011)، ويضم prx v2.22 مرة واحدة.
- بدون تغيير: كل شي من v2.21 (تجاهل الضغط المتكرر أثناء التشغيل)، وv2.20 (يد التحكم الأولى فقط)،
  السلوتات 1-10، صانع الكومبو، تعديل التوقيت، فجوة 0.00، اختصارات عصا اليمين، سرعة اللعبة، الصحة، الأوفرلاي، صيغ الملفات.
- اختبارات الهوست: كل المجموعات ناجحة (test, v2.13, v2.14, v2.16, v2.17, v2.18, v2.19, v2.20, v2.21, ini) و ASan+UBSan نظيف.
- ما تم اختباره على PS4: كل شي في هذا الإصدار.

تيكن مودز v2.03 (الإضافة v2.21، المثبّت TABX00011 v02.03)
=======================================================

ما الجديد في v2.03
------------------
- ميزة واحدة جديدة: منع الضغط المتكرر على أزرار تشغيل الكومبو أثناء تنفيذ الكومبو.
  - أثناء تشغيل الكومبو، الضغط المتكرر أو الاستمرار بالضغط على R3 أو L3 (أو L3+R3 أو عصا اليمين) يُتجاهل تماماً: لا يلغي الكومبو الحالي ولا يعيده من الأول ولا يبدأ كومبو جديد إلا بعد انتهاء الكومبو الأول بالكامل.
  - إذا ضلّيت كابس على R3 أو L3 (أو العصا اليمين) لحد ما يخلص الكومبو وتركتها بعد ما خلص، ما بشغّل كومبو ثاني تلقائياً — لازم ضغطة جديدة بعد ما يخلص الكومبو الأول.
  - فتح قائمة المود (L3 + OPTIONS) أثناء الكومبو لسا شغّال طبيعي ويوقف الكومبو ويفتح القائمة.
  - ضغط أي زر لعب عادي (مربع / مثلث / إكس / دائرة / الأسهم / L1 / R1 إلخ) أثناء الكومبو لسا يلغي الكومبو مباشرة زي قبل.
- كل ميزات v2.02 (اليد الأولى فقط، 10 خانات، صانع الكومبو، تعديل التوقيت، الفاصل 0.00، اختصارات عصا اليمين، التبطيء، الصحة، العرض على الشاشة) بقيت كما هي تماماً بدون أي تغيير.

قبل التثبيت
----------
- احذف أي ملف tekken_memsearch*.prx من /data/GoldHEN/plugins/، واحذف سطره من plugins.ini.
- ثبّت Tekken_Mods_Installer_v2.03.pkg (الإضافة tekken_combo_macro v2.21).

الحالة
-----
- الفحص كان على الكمبيوتر فقط (اختبارات الكود، وبناء المثبّت، والتحقق من الحزمة).
- ما انجرب على البلايستيشن. لا تعتبره شغّال قبل ما تجرّب.

=======================================================

TEKKEN MODS v2.04 (plugin v2.22, installer TABX00011 v02.04)
===========================================================

What is new in v2.04
--------------------
- FIXED: slot 10 ("10 Hit Combo 1") said 10 presses; the combo really presses 12 buttons
  (press 1 holds Square + D-pad down + right). The count is now taken from the steps
  themselves, so it matches the same combo re-saved from the Edit timing page.
  A combo already on the console is never replaced: the seed only writes when slot10.bin is missing.
- CHANGED: settings are written once when the menu closes, not on every arrow press.
  combo_slot.cfg, overlay.cfg and stick_slots.cfg now cost one write per menu session, and a pending
  write is flushed on plugin unload, so a value is never lost. Menu values and playback are unchanged.
- FIXED: the installer PKG was missing sce_module/libc.prx and sce_module/libSceFios2.prx, which the app
  is built against. It installed fine and then died on launch ("data of the application is corrupted").
  Both modules are packaged again; the file set matches the working v2.03 build.
- ADDED: Makefile check-modules refuses to package without those two modules (Sony runtime files, not in
  git - copy them from the toolchain samples/hello_world/sce_module/).
- FIXED: the installer hides the launch splash screen, so OK/FAILED is visible right away instead of
  the launch image sitting frozen on top of it.
- FIXED: plugin_load is idempotent; a GoldHEN reload can no longer double-hook or leak buffers.
- ADDED: sys_dynlib_load_prx result is checked and logged with the decoded errno.
- ADDED: installer Makefile check-ids validates TITLE_ID / CONTENT_ID (catches 0x80990055 at build time).
- Not tested on the PS4: everything in this release.

TEKKEN MODS v2.03 (plugin v2.21, installer TABX00011 v02.03)
============================================================

What changed in v2.03
---------------------
- One change only: prevent repeated combo trigger presses while a combo is already playing.
  - While a combo is playing, tapping or holding R3, L3 (or L3+R3, or pushing the right stick) is completely
    ignored: it never cancels the active combo and never restarts or queues a new combo until the current
    combo finishes all of its steps.
  - Holding R3, L3, or the right stick past the end of the combo and releasing afterward will NOT fire a
    second combo; a fresh press (or stick re-center + push) after the combo finishes is required.
  - Opening the mod menu with L3 + OPTIONS during playback still works normally (stops playback and opens menu).
  - Pressing any normal gameplay button (Square/Triangle/Cross/Circle/D-pad/L1/R1/etc.) during playback still
    cancels playback immediately as before.
- Everything from v2.02 (first controller only, 10 slots, combo builder, Edit timing, 0.00 gap, right-stick
  shortcuts, slow motion, health, on-screen overlay) is completely unchanged.

Before you install
------------------
- Delete any tekken_memsearch*.prx from /data/GoldHEN/plugins/, and its line in plugins.ini.
- Install Tekken_Mods_Installer_v2.03.pkg (plugin tekken_combo_macro v2.21).

Status
------
- Checked on the computer only: host tests, the build of the plugin and the installer, and the package checks.
- NOT tested on the PS4. Do not treat it as working until you try it.
