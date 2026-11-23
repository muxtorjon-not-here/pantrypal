/* PantryPal languages: English (default), Russian, Uzbek.
 * The pages in app.js are written in English. After a page is drawn, translatePage() replaces every
 * English text it knows (and placeholders / tooltips) with the chosen language. So app.js stays readable,
 * and a missing translation simply shows the English text.
 * Recipe texts, ingredient names and names typed by users are data, not interface, and stay as they are.
 * For texts with numbers inside, the key has {0}, {1}...: "Showing {0} of {1} recipes".
 */
"use strict";

const LANGUAGES = ["en", "ru", "uz"];
let LANG = "en";
try { LANG = localStorage.getItem("pp-lang") || "en"; } catch { /* storage blocked */ }
if (!LANGUAGES.includes(LANG)) LANG = "en";
document.documentElement.lang = LANG;

// [English, Русский, O'zbekcha]. Keys have no emoji and no end punctuation (".", "?", "!", ":", "…").
const PHRASES = [
  // ---- top bar, navigation, footer
  ["Home", "Главная", "Bosh sahifa"],
  ["Pantry", "Продукты", "Mahsulotlar"],
  ["Recipes", "Рецепты", "Retseptlar"],
  ["Shopping", "Покупки", "Xaridlar"],
  ["Favorites", "Избранное", "Sevimlilar"],
  ["My kitchen", "Моя кухня", "Mening oshxonam"],
  ["Admin", "Админ", "Admin"],
  ["Skip to content", "Перейти к содержимому", "Asosiy qismga o'tish"],
  ["PantryPal home", "Главная PantryPal", "PantryPal bosh sahifasi"],
  ["Add your own recipe", "Добавить свой рецепт", "O'z retseptingizni qo'shing"],
  ["Switch light/dark", "Светлая/тёмная тема", "Yorug'/qorong'i mavzu"],
  ["Switch light or dark theme", "Переключить светлую или тёмную тему", "Yorug' yoki qorong'i mavzuni almashtirish"],
  ["Loading PantryPal", "Загрузка PantryPal", "PantryPal yuklanmoqda"],
  ["Loading", "Загрузка", "Yuklanmoqda"],
  ["Computer Programming, Central Asian University", "Computer Programming, Central Asian University", "Computer Programming, Central Asian University"],
  ["About the project", "О проекте", "Loyiha haqida"],
  ["Add a recipe", "Добавить рецепт", "Retsept qo'shish"],
  ["My account", "Мой аккаунт", "Mening hisobim"],
  ["Admin panel", "Панель администратора", "Admin paneli"],
  ["Log out", "Выйти", "Chiqish"],
  ["Log in", "Войти", "Kirish"],
  ["Sign up", "Регистрация", "Ro'yxatdan o'tish"],
  ["User", "Пользователь", "Foydalanuvchi"],
  ["Owner", "Владелец", "Egasi"],
  ["Moderator", "Модератор", "Moderator"],
  ["owner", "владелец", "egasi"],
  ["moderator", "модератор", "moderator"],
  ["user", "пользователь", "foydalanuvchi"],
  ["Choose mode", "Выберите режим", "Rejimni tanlang"],
  ["Use PantryPal like a normal user", "Пользоваться PantryPal как обычный пользователь", "PantryPal'dan oddiy foydalanuvchi kabi foydalanish"],
  ["Show the admin tools", "Показать инструменты администратора", "Admin vositalarini ko'rsatish"],
  ["Verify email", "Подтвердите почту", "Pochtani tasdiqlang"],
  ["Add email", "Добавьте почту", "Pochta qo'shing"],
  ["Hide announcement", "Скрыть объявление", "E'lonni yashirish"],

  // ---- start-up, errors
  ["Waking up the server", "Сервер просыпается", "Server uyg'onmoqda"],
  ["The free server sleeps when nobody uses it. This can take up to a minute", "Бесплатный сервер засыпает, когда им никто не пользуется. Это может занять до минуты", "Bepul server hech kim foydalanmaganda uxlaydi. Bu bir daqiqagacha vaqt olishi mumkin"],
  ["Cannot reach the PantryPal server", "Не удаётся связаться с сервером PantryPal", "PantryPal serveriga ulanib bo'lmadi"],
  ["Please check your internet connection and reload this page", "Проверьте подключение к интернету и обновите страницу", "Internet aloqasini tekshiring va sahifani yangilang"],
  ["Reload", "Обновить", "Yangilash"],
  ["Something went wrong", "Что-то пошло не так", "Nimadir noto'g'ri ketdi"],
  ["Please try again in a moment", "Попробуйте ещё раз через минуту", "Birozdan so'ng qayta urinib ko'ring"],
  ["Could not load this page", "Не удалось загрузить страницу", "Sahifani yuklab bo'lmadi"],
  ["Go home", "На главную", "Bosh sahifaga"],
  ["Please log in again", "Пожалуйста, войдите снова", "Iltimos, qaytadan kiring"],

  // ---- home
  ["Cook with what you have", "Готовьте из того, что есть", "Borini pishiring"],
  ["Pick the ingredients you have", "Выберите продукты, которые у вас есть", "Bor mahsulotlaringizni tanlang"],
  ["Get the meals you can cook", "Получите блюда, которые можно приготовить", "Tayyorlash mumkin bo'lgan taomlarni oling"],
  ["with every step", "с каждым шагом", "har bir qadami bilan"],
  ["PantryPal turns a half-empty dorm fridge into real meals. Less food waste, less money on delivery, more confidence in the kitchen", "PantryPal превращает полупустой холодильник в общежитии в настоящую еду. Меньше выброшенных продуктов, меньше денег на доставку, больше уверенности на кухне", "PantryPal yotoqxonadagi yarim bo'sh muzlatkichni haqiqiy taomga aylantiradi. Kamroq isrof, yetkazib berishga kamroq pul, oshxonada ko'proq ishonch"],
  ["Pick ingredients", "Выбрать продукты", "Mahsulotlarni tanlash"],
  ["Find recipes", "Найти рецепты", "Retseptlarni topish"],
  ["Surprise me", "Удиви меня", "Meni hayratlantir"],
  ["items in your pantry", "продуктов у вас", "mahsulot bor"],
  ["meals ready to cook", "блюд можно приготовить", "taom tayyorlash mumkin"],
  ["missing only 1–2 items", "не хватает 1–2 продуктов", "1–2 ta mahsulot yetishmaydi"],
  ["meals cooked", "блюд приготовлено", "taom tayyorlandi"],
  ["saved", "сэкономлено", "tejaldi"],
  ["Cook your first meal to start tracking savings", "Приготовьте первое блюдо, чтобы считать экономию", "Tejamkorlikni hisoblash uchun birinchi taomingizni tayyorlang"],
  ["Use soon", "Использовать скоро", "Tez ishlating"],
  ["expired", "просрочено", "muddati o'tgan"],
  ["today", "сегодня", "bugun"],
  ["d", "дн.", "kun"],
  ["more", "ещё", "yana"],
  ["Recipes that use these are shown first", "Рецепты с ними показаны первыми", "Ular ishlatiladigan retseptlar birinchi ko'rsatiladi"],
  ["See recipes", "Смотреть рецепты", "Retseptlarni ko'rish"],
  ["Best matches right now", "Лучшие совпадения сейчас", "Hozirgi eng mos retseptlar"],
  ["All recipes", "Все рецепты", "Barcha retseptlar"],
  ["Your pantry is empty", "У вас пока нет продуктов", "Mahsulotlaringiz hali yo'q"],
  ["Add what you have at home and PantryPal will find meals you can cook", "Добавьте, что есть дома, и PantryPal найдёт блюда, которые можно приготовить", "Uyda bor narsalarni qo'shing, PantryPal tayyorlash mumkin bo'lgan taomlarni topadi"],
  ["How it works", "Как это работает", "Qanday ishlaydi"],
  ["Pick what you have", "Выберите, что есть", "Borini tanlang"],
  ["Type ingredients or tap them from the list. Typos like “tomatos”, plurals and Uzbek names like “tuxum” are understood", "Введите продукты или выберите из списка. Опечатки вроде «tomatos», множественное число и узбекские названия вроде «tuxum» понимаются", "Mahsulotlarni yozing yoki ro'yxatdan tanlang. «tomatos» kabi xatolar, ko'plik va «tuxum» kabi o'zbekcha nomlar tushuniladi"],
  ["Get matching meals", "Получите подходящие блюда", "Mos taomlarni oling"],
  ["The Smart Matcher shows meals you can cook now and ones missing only one or two items, filtered by time, diet, budget and equipment", "Умный подбор показывает блюда, которые можно приготовить сейчас, и те, где не хватает одного-двух продуктов, с фильтрами по времени, диете, бюджету и технике", "Aqlli tanlov hozir tayyorlash mumkin bo'lgan va bir-ikki mahsuloti yetishmaydigan taomlarni vaqt, parhez, byudjet va jihozlar bo'yicha ko'rsatadi"],
  ["Cook step by step", "Готовьте шаг за шагом", "Qadamma-qadam pishiring"],
  ["Follow short numbered steps with built-in timers. Missing items go to your shopping list with a price estimate", "Следуйте коротким шагам со встроенными таймерами. Недостающие продукты попадают в список покупок с примерной ценой", "Taymerli qisqa qadamlarga amal qiling. Yetishmaydigan mahsulotlar taxminiy narxi bilan xarid ro'yxatiga tushadi"],

  // ---- pantry
  ["My pantry", "Мои продукты", "Mening mahsulotlarim"],
  ["Add what you have at home. Add an expiry date to food that goes off soon and PantryPal will suggest recipes that use it first", "Добавьте, что есть дома. Укажите срок годности у скоропортящихся продуктов, и PantryPal сначала предложит рецепты с ними", "Uyda bor narsalarni qo'shing. Tez buziladigan mahsulotlarga yaroqlilik muddatini kiriting, PantryPal avval ularni ishlatadigan retseptlarni taklif qiladi"],
  ["Add an ingredient", "Добавить продукт", "Mahsulot qo'shish"],
  ["Ingredient name", "Название продукта", "Mahsulot nomi"],
  ["e.g. eggs, pomidor, chiken", "например, яйца, помидор, chiken", "masalan, tuxum, pomidor, chiken"],
  ["Expiry date (optional", "Срок годности (необязательно", "Yaroqlilik muddati (ixtiyoriy"],
  ["Add", "Добавить", "Qo'shish"],
  ["Expiry date is optional. Typos, Uzbek and Russian names are fine", "Срок годности указывать не обязательно. Опечатки, узбекские и русские названия — не проблема", "Yaroqlilik muddati ixtiyoriy. Xatolar, o'zbekcha va ruscha nomlar ham bo'ladi"],
  ["Quick pick", "Быстрый выбор", "Tez tanlash"],
  ["Filter", "Фильтр", "Filtr"],
  ["Filter ingredient list", "Фильтр списка продуктов", "Mahsulotlar ro'yxatini filtrlash"],
  ["In your pantry", "У вас есть", "Sizda bor"],
  ["Clear", "Очистить", "Tozalash"],
  ["Nothing here yet. Tap ingredients on the left to add them", "Пока пусто. Нажмите на продукты слева, чтобы добавить их", "Hozircha bo'sh. Qo'shish uchun chapdagi mahsulotlarni bosing"],
  ["Expired", "Просрочено", "Muddati o'tgan"],
  ["Today", "Сегодня", "Bugun"],
  ["Expiry date", "Срок годности", "Yaroqlilik muddati"],
  ["Expiry date saved", "Срок годности сохранён", "Yaroqlilik muddati saqlandi"],
  ["Type an ingredient first", "Сначала введите продукт", "Avval mahsulot nomini yozing"],
  ["Try a simpler name, or pick from the list below", "Попробуйте более простое название или выберите из списка ниже", "Soddaroq nom yozing yoki quyidagi ro'yxatdan tanlang"],
  ["Did you mean one of these", "Вы имели в виду одно из этих", "Shulardan birini nazarda tutdingizmi"],
  ["Clear your pantry", "Очистить список продуктов", "Mahsulotlar ro'yxatini tozalaysizmi"],
  ["This removes all", "Будут удалены все", "Hammasi o'chiriladi"],
  ["items. Your recipes, favorites and history stay", "продукты. Рецепты, избранное и история останутся", "ta mahsulot. Retseptlar, sevimlilar va tarix qoladi"],
  ["Clear pantry", "Очистить", "Tozalash"],
  ["No ingredient matches", "Нет подходящих продуктов", "Mos mahsulot yo'q"],
  ["cat:vegetable", "Овощи", "Sabzavotlar"], ["cat:fruit", "Фрукты", "Mevalar"], ["cat:herb", "Зелень", "Ko'katlar"],
  ["cat:grain", "Крупы и мучное", "Don va un mahsulotlari"], ["cat:legume", "Бобовые", "Dukkaklilar"], ["cat:dairy", "Молочное", "Sut mahsulotlari"],
  ["cat:egg", "Яйца", "Tuxum"], ["cat:meat", "Мясо", "Go'sht"], ["cat:fish", "Рыба", "Baliq"], ["cat:sauce", "Соусы", "Souslar"],
  ["cat:spice", "Специи", "Ziravorlar"], ["cat:baking", "Выпечка", "Pishiriq uchun"], ["cat:sweet", "Сладкое", "Shirinliklar"],
  ["cat:nut", "Орехи", "Yong'oqlar"], ["cat:staple", "Основное", "Asosiy"], ["cat:other", "Другое", "Boshqa"],

  // ---- recipes list and filters
  ["Recipes for you", "Рецепты для вас", "Siz uchun retseptlar"],
  ["Meals you can cook now and meals missing only one or two ingredients, sorted ready-first", "Блюда, которые можно приготовить сейчас, и блюда, где не хватает одного-двух продуктов. Готовые — первыми", "Hozir tayyorlash mumkin bo'lgan va bir-ikki mahsuloti yetishmaydigan taomlar, tayyorlari birinchi"],
  ["Look around freely. Create a free account to match recipes with the food you have at home", "Смотрите свободно. Создайте бесплатный аккаунт, чтобы подбирать рецепты по продуктам, которые есть дома", "Bemalol ko'ring. Uydagi mahsulotlarga mos retseptlar uchun bepul hisob oching"],
  ["Create a free account", "Создать бесплатный аккаунт", "Bepul hisob ochish"],
  ["Add recipe", "Добавить рецепт", "Retsept qo'shish"],
  ["Student Mode", "Студенческий режим", "Talaba rejimi"],
  ["Student Mode filters", "Фильтры студенческого режима", "Talaba rejimi filtrlari"],
  ["Max cooking time", "Макс. время готовки", "Eng ko'p pishirish vaqti"],
  ["Any", "Любое", "Istalgan"],
  ["Diet", "Диета", "Parhez"],
  ["Veggie", "Вегетар.", "Vegetarian"],
  ["Vegan", "Веган", "Vegan"],
  ["Vegetarian", "Вегетарианское", "Vegetarian"],
  ["Meat", "Мясное", "Go'shtli"],
  ["Missing ingredients allowed", "Сколько продуктов может не хватать", "Nechta mahsulot yetishmasligi mumkin"],
  ["None", "Нет", "Yo'q"],
  ["Max extra spend", "Макс. доп. расходы", "Eng ko'p qo'shimcha xarajat"],
  ["Any amount", "Любая сумма", "Istalgan summa"],
  ["Up to 5,000 so'm", "До 5 000 сум", "5 000 so'mgacha"],
  ["Up to 15,000 so'm", "До 15 000 сум", "15 000 so'mgacha"],
  ["Up to 30,000 so'm", "До 30 000 сум", "30 000 so'mgacha"],
  ["Up to 60,000 so'm", "До 60 000 сум", "60 000 so'mgacha"],
  ["so'm", "сум", "so'm"],
  ["My equipment", "Моя техника", "Mening jihozlarim"],
  ["Stove", "Плита", "Plita"],
  ["Oven", "Духовка", "Duxovka"],
  ["Microwave", "Микроволновка", "Mikroto'lqinli pech"],
  ["Kettle", "Чайник", "Choynak"],
  ["No-cook recipes are always shown", "Рецепты без готовки показываются всегда", "Pishirishsiz retseptlar doim ko'rsatiladi"],
  ["Assume basics", "Базовое есть", "Asosiylari bor deb hisoblash"],
  ["salt, pepper, oil, water", "соль, перец, масло, вода", "tuz, murch, yog', suv"],
  ["Search recipes, ingredients or tags (e.g. soup, uzbek, rice", "Поиск рецептов, продуктов или тегов (например, soup, uzbek, rice", "Retsept, mahsulot yoki teg qidirish (masalan, soup, uzbek, rice"],
  ["Search recipes", "Поиск рецептов", "Retseptlarni qidirish"],
  ["Show all recipes", "Показать все рецепты", "Barcha retseptlarni ko'rsatish"],
  ["Finding recipes", "Ищем рецепты", "Retseptlar qidirilmoqda"],
  ["Ready to cook", "Можно готовить", "Tayyorlash mumkin"],
  ["Missing a few items", "Не хватает нескольких продуктов", "Bir nechta mahsulot yetishmaydi"],
  ["Other recipes", "Другие рецепты", "Boshqa retseptlar"],
  ["Show all", "Показать все", "Hammasini ko'rsatish"],
  ["No recipes match", "Нет подходящих рецептов", "Mos retsept yo'q"],
  ["Add ingredients", "Добавить продукты", "Mahsulot qo'shish"],
  ["Nothing is fully ready yet. The meals below need only a few more items — add them to your shopping list from the recipe page", "Пока нет полностью готовых блюд. Для блюд ниже нужно лишь несколько продуктов — добавьте их в список покупок на странице рецепта", "Hozircha to'liq tayyor taom yo'q. Quyidagi taomlarga bir nechta mahsulot kerak — ularni retsept sahifasidan xarid ro'yxatiga qo'shing"],
  ["Showing {0} of {1} recipes", "Показано {0} из {1} рецептов", "{1} ta retseptdan {0} tasi ko'rsatilmoqda"],
  ["Missing", "Не хватает", "Yetishmaydi"],
  ["My recipe", "Мой рецепт", "Mening retseptim"],
  ["No cooking", "Без готовки", "Pishirishsiz"],
  ["Favorite", "Избранное", "Sevimli"],
  // After a number ("⏱ 25 min", "🍽 2 servings") only the word is looked up.
  ["min", "мин", "daq"],
  ["serving", "порция", "porsiya"], ["servings", "порций", "porsiya"],
  ["time", "раз", "marta"], ["times", "раз", "marta"], ["cooked", "приготовлено", "pishirilgan"],
  ["rating", "оценка", "baho"], ["ratings", "оценок", "baho"],
  ["item", "продукт", "mahsulot"], ["items", "продуктов", "mahsulot"],
  ["account", "аккаунт", "hisob"], ["accounts", "аккаунтов", "hisob"],
  ["no cooking", "без готовки", "pishirishsiz"],
  ["Easy", "Легко", "Oson"], ["Medium", "Средне", "O'rtacha"], ["Hard", "Сложно", "Qiyin"],
  ["easy", "легко", "oson"], ["medium", "средне", "o'rtacha"], ["hard", "сложно", "qiyin"],

  // ---- recipe page
  ["Back to recipes", "Назад к рецептам", "Retseptlarga qaytish"],
  ["Back to the recipe", "Назад к рецепту", "Retseptga qaytish"],
  ["Shared by", "Автор", "Muallif"],
  ["you", "вы", "siz"],
  ["Your rating", "Ваша оценка", "Sizning bahoyingiz"],
  ["Be the first to rate", "Оцените первым", "Birinchi bo'lib baholang"],
  ["Start cooking", "Начать готовить", "Pishirishni boshlash"],
  ["Watch on YouTube", "Смотреть на YouTube", "YouTube'da ko'rish"],
  ["Saved", "Сохранено", "Saqlangan"],
  ["Save", "Сохранить", "Saqlash"],
  ["♥ Saved", "♥ Сохранено", "♥ Saqlangan"],
  ["♡ Save", "♡ Сохранить", "♡ Saqlash"],
  ["Add {0} missing item(s)", "Добавить недостающее ({0})", "Yetishmaganlarni qo'shish ({0})"],
  ["Sign up to save it", "Зарегистрируйтесь, чтобы сохранить", "Saqlash uchun ro'yxatdan o'ting"],
  ["I cooked this", "Я приготовил(а)", "Men tayyorladim"],
  ["Print", "Печать", "Chop etish"],
  ["Print recipe", "Распечатать рецепт", "Retseptni chop etish"],
  ["Edit", "Изменить", "Tahrirlash"],
  ["Delete", "Удалить", "O'chirish"],
  ["Ingredients", "Ингредиенты", "Masalliqlar"],
  ["Missing items cost about", "Недостающее стоит примерно", "Yetishmaganlar taxminan turadi"],
  ["You have everything you need", "У вас есть всё необходимое", "Kerakli hamma narsa bor"],
  ["optional", "необязательно", "ixtiyoriy"],
  ["use soon", "скоро испортится", "tez ishlating"],
  ["on shopping list", "в списке покупок", "xarid ro'yxatida"],
  ["basic", "базовое", "asosiy"],
  ["You have it", "У вас есть", "Sizda bor"],
  ["Basic — assumed you have it", "Базовое — считаем, что есть", "Asosiy — bor deb hisoblanadi"],
  ["Optional · you have it", "Необязательно · есть", "Ixtiyoriy · bor"],
  ["Optional", "Необязательно", "Ixtiyoriy"],
  ["Steps", "Шаги", "Qadamlar"],
  ["Video of this step", "Видео этого шага", "Ushbu qadam videosi"],
  ["Thanks for rating", "Спасибо за оценку", "Baholaganingiz uchun rahmat"],
  ["Saved to favorites", "Добавлено в избранное", "Sevimlilarga qo'shildi"],
  ["Removed from favorites", "Удалено из избранного", "Sevimlilardan olib tashlandi"],
  ["Nice cooking", "Отличная готовка", "Zo'r pishirdingiz"],
  ["to your cooking history", "в историю готовки", "pishirish tarixiga"],
  ["Remove the ingredients I used from my pantry", "Убрать использованные продукты из моего списка", "Ishlatilgan mahsulotlarni ro'yxatimdan olib tashlash"],
  ["basics like salt and oil stay", "базовые вроде соли и масла останутся", "tuz va yog' kabi asosiylari qoladi"],
  ["Well done! Create a free account to keep your cooking history", "Отлично! Создайте бесплатный аккаунт, чтобы вести историю готовки", "Barakalla! Pishirish tarixini saqlash uchun bepul hisob oching"],

  // ---- cook mode, timers
  ["Exit", "Выход", "Chiqish"],
  ["Step", "Шаг", "Qadam"],
  ["of", "из", "/"],
  ["Start timer", "Запустить таймер", "Taymerni boshlash"],
  ["Pause", "Пауза", "To'xtatish"],
  ["Reset", "Сброс", "Qayta boshlash"],
  ["Run in background", "В фоне", "Fonda ishlatish"],
  ["Keep this timer running in the corner while you continue", "Оставить таймер в углу, пока вы продолжаете", "Davom etayotganingizda taymer burchakda ishlab tursin"],
  ["You need", "Понадобится", "Kerak bo'ladi"],
  ["Back", "Назад", "Orqaga"],
  ["Next step", "Следующий шаг", "Keyingi qadam"],
  ["Finish", "Готово", "Tugatish"],
  ["Time's up! Go to the next step when ready", "Время вышло! Переходите к следующему шагу, когда будете готовы", "Vaqt tugadi! Tayyor bo'lganingizda keyingi qadamga o'ting"],
  ["Done", "Готово", "Tayyor"],
  ["Dismiss timer", "Убрать таймер", "Taymerni yopish"],

  // ---- shopping
  ["Shopping list", "Список покупок", "Xarid ro'yxati"],
  ["Missing ingredients from recipes land here, with a price estimate. Tick items as you buy them, then move them to your pantry in one click", "Сюда попадают недостающие продукты из рецептов с примерной ценой. Отмечайте купленное и одним нажатием переносите в свои продукты", "Retseptlardagi yetishmaydigan mahsulotlar taxminiy narxi bilan shu yerga tushadi. Sotib olganlaringizni belgilang va bir bosishda mahsulotlaringizga o'tkazing"],
  ["Copy", "Копировать", "Nusxalash"],
  ["Add an item (e.g. milk, bread, dish soap", "Добавьте товар (например, молоко, хлеб, средство для посуды", "Narsa qo'shing (masalan, sut, non, idish yuvish vositasi"],
  ["Item to buy", "Что купить", "Nima sotib olish kerak"],
  ["Still to buy", "Осталось купить", "Hali sotib olinmagan"],
  ["bought", "куплено", "sotib olindi"],
  ["Move bought items to pantry", "Перенести купленное в продукты", "Sotib olinganlarni mahsulotlarga o'tkazish"],
  ["Remove bought items", "Удалить купленное", "Sotib olinganlarni o'chirish"],
  ["Clear list", "Очистить список", "Ro'yxatni tozalash"],
  ["Clear whole list", "Очистить весь список", "Butun ro'yxatni tozalash"],
  ["Clear the whole list", "Очистить весь список", "Butun ro'yxatni tozalaysizmi"],
  ["Your list is empty", "Список пуст", "Ro'yxat bo'sh"],
  ["Open a recipe that is missing something and tap “Add missing items", "Откройте рецепт, где чего-то не хватает, и нажмите «Добавить недостающее", "Biror narsasi yetishmaydigan retseptni oching va «Yetishmaganlarni qo'shish"],
  ["Estimated total", "Примерная сумма", "Taxminiy jami"],
  ["Summary", "Итого", "Xulosa"],
  ["Prices are rough Tashkent supermarket prices for a typical pack", "Цены — примерные цены супермаркетов Ташкента за обычную упаковку", "Narxlar — Toshkent supermarketlaridagi oddiy qadoq uchun taxminiy narxlar"],
  ["Copied to clipboard", "Скопировано", "Nusxalandi"],
  ["Copied", "Скопировано", "Nusxalandi"],
  ["Could not copy. Try Print instead", "Не удалось скопировать. Попробуйте печать", "Nusxalab bo'lmadi. Chop etib ko'ring"],
  ["Shopping list cleared", "Список покупок очищен", "Xarid ro'yxati tozalandi"],

  // ---- favorites, stats
  ["No favorites yet", "Пока нет избранного", "Hozircha sevimlilar yo'q"],
  ["Tap the heart on any recipe to keep it here", "Нажмите на сердечко у любого рецепта, чтобы сохранить его здесь", "Saqlash uchun istalgan retseptdagi yurakchani bosing"],
  ["Browse recipes", "Смотреть рецепты", "Retseptlarni ko'rish"],
  ["Your cooking history and what it adds up to", "Ваша история готовки и её итоги", "Pishirish tarixingiz va uning natijalari"],
  ["day cooking streak", "дней подряд готовите", "kun ketma-ket pishiryapsiz"],
  ["items rescued before expiring", "продуктов спасено до порчи", "mahsulot buzilishdan qutqarildi"],
  ["Meals cooked per day over the last 7 days", "Блюд в день за последние 7 дней", "So'nggi 7 kunda kuniga tayyorlangan taomlar"],
  ["Last 7 days", "Последние 7 дней", "So'nggi 7 kun"],
  ["History", "История", "Tarix"],
  ["Nothing yet. After cooking, tap “I cooked this” on the recipe page", "Пока ничего. После готовки нажмите «Я приготовил(а)» на странице рецепта", "Hozircha hech narsa. Pishirgandan keyin retsept sahifasida «Men tayyorladim» tugmasini bosing"],

  // ---- recipe form
  ["Recipe name", "Название рецепта", "Retsept nomi"],
  ["Short description", "Краткое описание", "Qisqa tavsif"],
  ["One sentence that makes people want to cook it", "Одно предложение, после которого захочется приготовить", "Pishirgisi keltiradigan bitta gap"],
  ["Time (minutes", "Время (минуты", "Vaqt (daqiqa"],
  ["Servings", "Порций", "Porsiya"],
  ["Difficulty", "Сложность", "Qiyinlik"],
  ["Cuisine", "Кухня", "Oshxona"],
  ["Icon", "Иконка", "Belgi"],
  ["Tags", "Теги", "Teglar"],
  ["Equipment needed", "Нужная техника", "Kerakli jihozlar"],
  ["Ingredient", "Продукт", "Mahsulot"],
  ["Amount", "Количество", "Miqdori"],
  ["Remove ingredient", "Убрать продукт", "Mahsulotni olib tashlash"],
  ["Step text", "Текст шага", "Qadam matni"],
  ["Describe this step", "Опишите этот шаг", "Ushbu qadamni tasvirlang"],
  ["Remove step", "Убрать шаг", "Qadamni olib tashlash"],
  ["Timer: minutes (5), seconds (45s) or m:ss", "Таймер: минуты (5), секунды (45s) или м:сс", "Taymer: daqiqa (5), soniya (45s) yoki d:ss"],
  ["YouTube video of the whole dish (optional", "Видео всего блюда на YouTube (необязательно", "Butun taomning YouTube videosi (ixtiyoriy"],
  ["Please fix the following", "Исправьте, пожалуйста", "Iltimos, quyidagilarni tuzating"],
  ["You cannot edit this recipe", "Вы не можете изменить этот рецепт", "Siz bu retseptni tahrirlay olmaysiz"],
  ["Recipe deleted", "Рецепт удалён", "Retsept o'chirildi"],
  ["Photo", "Фото", "Rasm"],
  ["Video", "Видео", "Video"],

  // ---- login / sign up / password
  ["Your pantry", "Ваши продукты", "Mahsulotlaringiz"],
  ["your recipes", "ваши рецепты", "retseptlaringiz"],
  ["your account", "ваш аккаунт", "hisobingiz"],
  ["Sign up to keep your own pantry, favorites, shopping list and cooking history. Rate recipes and share your own with everyone", "Зарегистрируйтесь, чтобы хранить свои продукты, избранное, список покупок и историю готовки. Оценивайте рецепты и делитесь своими", "Mahsulotlaringiz, sevimlilaringiz, xarid ro'yxatingiz va pishirish tarixingizni saqlash uchun ro'yxatdan o'ting. Retseptlarni baholang va o'zingiznikini ulashing"],
  ["Matches meals to the food you already have", "Подбирает блюда к продуктам, которые у вас уже есть", "Taomlarni sizda bor mahsulotlarga moslaydi"],
  ["Step-by-step cooking with timers and videos", "Готовка по шагам с таймерами и видео", "Taymer va videolar bilan qadamma-qadam pishirish"],
  ["Browse recipes without an account", "Смотреть рецепты без аккаунта", "Hisobsiz retseptlarni ko'rish"],
  ["New sign-ups are closed at the moment", "Регистрация сейчас закрыта", "Hozircha ro'yxatdan o'tish yopiq"],
  ["or", "или", "yoki"],
  ["Your name", "Ваше имя", "Ismingiz"],
  ["e.g. Ali Valiyev", "например, Ali Valiyev", "masalan, Ali Valiyev"],
  ["Email", "Эл. почта", "Elektron pochta"],
  ["Username", "Имя пользователя", "Foydalanuvchi nomi"],
  ["Username or email", "Имя пользователя или почта", "Foydalanuvchi nomi yoki pochta"],
  ["letters, digits and", "буквы, цифры и", "harflar, raqamlar va"],
  ["Password", "Пароль", "Parol"],
  ["Repeat password", "Повторите пароль", "Parolni takrorlang"],
  ["At least 8 characters with a letter and a digit", "Минимум 8 символов, с буквой и цифрой", "Kamida 8 ta belgi, harf va raqam bilan"],
  ["Email me about new recipes and updates", "Присылать мне письма о новых рецептах и обновлениях", "Yangi retseptlar va yangiliklar haqida xat yuborilsin"],
  ["Keep me logged in for 30 days", "Не выходить 30 дней", "30 kun tizimda qolish"],
  ["Create account", "Создать аккаунт", "Hisob ochish"],
  ["Already have an account", "Уже есть аккаунт", "Hisobingiz bormi"],
  ["New here", "Впервые здесь", "Yangimisiz"],
  ["Create an account", "Создать аккаунт", "Hisob ochish"],
  ["Forgot your password", "Забыли пароль", "Parolni unutdingizmi"],
  ["Enter your email or username. If your email is verified, we send you a link to choose a new password", "Введите почту или имя пользователя. Если почта подтверждена, мы пришлём ссылку для нового пароля", "Pochta yoki foydalanuvchi nomini kiriting. Pochtangiz tasdiqlangan bo'lsa, yangi parol uchun havola yuboramiz"],
  ["No verified email? Ask the site owner to reset your password", "Нет подтверждённой почты? Попросите владельца сайта сбросить пароль", "Tasdiqlangan pochta yo'qmi? Sayt egasidan parolni tiklashni so'rang"],
  ["Send link", "Отправить ссылку", "Havola yuborish"],
  ["Cancel", "Отмена", "Bekor qilish"],
  ["Please fill in your username and password", "Введите имя пользователя и пароль", "Foydalanuvchi nomi va parolni kiriting"],
  ["Please enter your email address", "Введите адрес электронной почты", "Elektron pochta manzilini kiriting"],
  ["The two passwords are not the same", "Пароли не совпадают", "Ikki parol bir xil emas"],
  ["The two new passwords are not the same", "Новые пароли не совпадают", "Ikki yangi parol bir xil emas"],
  ["Could not load Google sign-in", "Не удалось загрузить вход через Google", "Google orqali kirishni yuklab bo'lmadi"],
  ["Choose a new password", "Выберите новый пароль", "Yangi parol tanlang"],
  ["for", "для", "uchun"],
  ["Save password", "Сохранить пароль", "Parolni saqlash"],
  ["Current password", "Текущий пароль", "Joriy parol"],
  ["New password", "Новый пароль", "Yangi parol"],
  ["Repeat new password", "Повторите новый пароль", "Yangi parolni takrorlang"],
  ["Please choose your own password to continue", "Чтобы продолжить, выберите свой пароль", "Davom etish uchun o'z parolingizni tanlang"],
  ["This is the first login of the owner account", "Это первый вход владельца", "Bu egasi hisobiga birinchi kirish"],
  ["The site owner reset your password", "Владелец сайта сбросил ваш пароль", "Sayt egasi parolingizni tikladi"],
  ["Password saved", "Пароль сохранён", "Parol saqlandi"],
  ["Password changed", "Пароль изменён", "Parol o'zgartirildi"],
  ["You are logged out", "Вы вышли", "Siz tizimdan chiqdingiz"],

  // ---- notices (email links)
  ["Email address confirmed", "Адрес почты подтверждён", "Pochta manzili tasdiqlandi"],
  ["Thank you! We can now send you news about PantryPal", "Спасибо! Теперь мы можем присылать вам новости PantryPal", "Rahmat! Endi sizga PantryPal yangiliklarini yubora olamiz"],
  ["This link does not work", "Эта ссылка не работает", "Bu havola ishlamaydi"],
  ["It may be older than 3 days, or you changed your email since. Open My account to get a new link", "Возможно, ей больше 3 дней или вы сменили почту. Откройте «Мой аккаунт», чтобы получить новую ссылку", "Ehtimol, u 3 kundan eski yoki pochtangizni o'zgartirgansiz. Yangi havola olish uchun «Mening hisobim»ni oching"],
  ["You are unsubscribed", "Вы отписались", "Obunadan chiqdingiz"],
  ["You will not get update emails anymore. You can turn them on again on the account page", "Вы больше не будете получать письма с новостями. Их можно снова включить на странице аккаунта", "Endi yangilik xatlarini olmaysiz. Ularni hisob sahifasida qayta yoqishingiz mumkin"],
  ["Log in and turn update emails off on the account page", "Войдите и отключите письма на странице аккаунта", "Kiring va hisob sahifasida xatlarni o'chiring"],

  // ---- account page
  ["Profile", "Профиль", "Profil"],
  ["Name shown on the site", "Имя на сайте", "Saytdagi ismingiz"],
  ["Save name", "Сохранить имя", "Ismni saqlash"],
  ["Name saved", "Имя сохранено", "Ism saqlandi"],
  ["member since", "с нами с", "a'zo bo'lgan sana"],
  ["Your role", "Ваша роль", "Sizning rolingiz"],
  ["You are a {0}. Use the User / {1} switch in the menu behind your round picture (top right) to move between using PantryPal normally and the admin tools", "Ваша роль: {0}. Переключатель «Пользователь / {1}» находится в меню под круглой иконкой справа вверху: так вы переходите между обычным режимом и инструментами администратора", "Sizning rolingiz: {0}. O'ng yuqoridagi dumaloq rasm ostidagi menyuda «Foydalanuvchi / {1}» tugmasi bor: u oddiy rejim va admin vositalari orasida almashtiradi"],
  ["You have no email address yet", "У вас ещё нет адреса почты", "Sizda hali pochta manzili yo'q"],
  ["Add one to get a password-reset link if you forget your password, and news about new recipes", "Добавьте его, чтобы получить ссылку для сброса пароля, если забудете его, и новости о новых рецептах", "Parolni unutsangiz tiklash havolasini va yangi retseptlar haqida xabarlarni olish uchun qo'shing"],
  ["verified", "подтверждена", "tasdiqlangan"],
  ["not verified", "не подтверждена", "tasdiqlanmagan"],
  ["We sent a link to this address. Open it to confirm the address (check the spam folder too)", "Мы отправили ссылку на этот адрес. Откройте её, чтобы подтвердить адрес (проверьте и папку «Спам»)", "Bu manzilga havola yubordik. Manzilni tasdiqlash uchun uni oching (Spam papkasini ham tekshiring)"],
  ["Send the link again", "Отправить ссылку ещё раз", "Havolani qayta yuborish"],
  ["Change", "Изменить", "O'zgartirish"],
  ["Email address", "Адрес почты", "Pochta manzili"],
  ["You will get update emails", "Вы будете получать письма с новостями", "Yangilik xatlarini olasiz"],
  ["No more update emails", "Писем с новостями больше не будет", "Endi yangilik xatlari kelmaydi"],
  ["Change password", "Сменить пароль", "Parolni o'zgartirish"],
  ["Add a password", "Добавить пароль", "Parol qo'shish"],
  ["You sign in with Google. Add a password to also log in with your username", "Вы входите через Google. Добавьте пароль, чтобы входить и по имени пользователя", "Siz Google orqali kirasiz. Foydalanuvchi nomi bilan ham kirish uchun parol qo'shing"],
  ["Changing your password logs you out on every other device", "Смена пароля выполнит выход на всех других устройствах", "Parolni o'zgartirish boshqa barcha qurilmalarda tizimdan chiqaradi"],
  ["Delete account", "Удалить аккаунт", "Hisobni o'chirish"],
  ["Deletes your pantry, favorites, shopping list, history and ratings. Recipes you shared stay on the site. This cannot be undone", "Удаляет ваши продукты, избранное, список покупок, историю и оценки. Ваши рецепты останутся на сайте. Это нельзя отменить", "Mahsulotlaringiz, sevimlilar, xarid ro'yxati, tarix va baholaringiz o'chiriladi. Ulashgan retseptlaringiz saytda qoladi. Buni qaytarib bo'lmaydi"],
  ["Delete my account", "Удалить мой аккаунт", "Hisobimni o'chirish"],
  ["Delete your account", "Удалить аккаунт", "Hisobingizni o'chirasizmi"],
  ["Type your password to confirm. Everything you saved will be removed", "Введите пароль для подтверждения. Всё сохранённое будет удалено", "Tasdiqlash uchun parolni kiriting. Saqlangan hamma narsa o'chiriladi"],
  ["Type your username to confirm. Everything you saved will be removed", "Введите имя пользователя для подтверждения. Всё сохранённое будет удалено", "Tasdiqlash uchun foydalanuvchi nomini kiriting. Saqlangan hamma narsa o'chiriladi"],
  ["Your account was deleted", "Ваш аккаунт удалён", "Hisobingiz o'chirildi"],

  // ---- admin
  ["panel", "панель", "paneli"],
  ["Everything here is checked again by the C++ server. Switch to User mode in the menu behind your round picture to use PantryPal like everyone else", "Всё здесь повторно проверяет C++ сервер. Переключитесь в режим «Пользователь» в меню под круглой иконкой, чтобы пользоваться PantryPal как все", "Bu yerdagi hamma narsani C++ server qayta tekshiradi. PantryPal'dan hamma kabi foydalanish uchun dumaloq rasm ostidagi menyuda «Foydalanuvchi» rejimiga o'ting"],
  ["Admin sections", "Разделы админки", "Admin bo'limlari"],
  ["Overview", "Обзор", "Umumiy"],
  ["Users", "Пользователи", "Foydalanuvchilar"],
  ["Recipes & media", "Рецепты и медиа", "Retseptlar va media"],
  ["Moderators", "Модераторы", "Moderatorlar"],
  ["Site", "Сайт", "Sayt"],
  ["Email users", "Письма пользователям", "Foydalanuvchilarga xat"],
  ["Activity log", "Журнал действий", "Faoliyat jurnali"],
  ["Admin tools are off", "Инструменты администратора выключены", "Admin vositalari o'chiq"],
  ["Switch to staff mode with the switch at the top of the page", "Включите режим персонала переключателем в меню", "Menyudagi tugma bilan xodim rejimini yoqing"],
  ["Cloud backup", "Облачная копия", "Bulutli zaxira"],
  ["Cloud backup is not working", "Облачная копия не работает", "Bulutli zaxira ishlamayapti"],
  ["Without the backup, accounts and pantries are lost whenever the free server restarts. Set PANTRYPAL_SYNC_REPO in Render (see README, section Deploy", "Без резервной копии аккаунты и продукты пропадают при каждом перезапуске бесплатного сервера. Укажите PANTRYPAL_SYNC_REPO в Render (см. README, раздел Deploy", "Zaxirasiz bepul server har qayta ishga tushganda hisoblar va mahsulotlar yo'qoladi. Render'da PANTRYPAL_SYNC_REPO ni sozlang (README, Deploy bo'limi"],
  ["Top rated", "Лучшие по оценкам", "Eng yuqori baholangan"],
  ["Most cooked", "Чаще всего готовят", "Eng ko'p tayyorlangan"],
  ["No ratings yet", "Оценок пока нет", "Hozircha baholar yo'q"],
  ["Nobody has cooked yet", "Пока никто не готовил", "Hali hech kim pishirmagan"],
  ["Your rights", "Ваши права", "Huquqlaringiz"],
  ["None. Ask the owner", "Нет. Спросите владельца", "Yo'q. Egasidan so'rang"],
  ["logged in this week", "входили на этой неделе", "shu hafta kirgan"],
  ["Search name, username or role", "Поиск по имени, логину или роли", "Ism, foydalanuvchi nomi yoki rol bo'yicha qidirish"],
  ["Search users", "Поиск пользователей", "Foydalanuvchilarni qidirish"],
  ["Download CSV", "Скачать CSV", "CSV yuklab olish"],
  ["Role", "Роль", "Rol"],
  ["Joined", "Регистрация", "Qo'shilgan"],
  ["Last login", "Последний вход", "Oxirgi kirish"],
  ["Fav", "Избр", "Sev"],
  ["Cooked", "Готовил", "Pishirgan"],
  ["No users match", "Пользователи не найдены", "Foydalanuvchi topilmadi"],
  ["Click a name to see that person's pantry, favorites and history", "Нажмите на имя, чтобы увидеть продукты, избранное и историю этого человека", "Shaxsning mahsulotlari, sevimlilari va tarixini ko'rish uchun ismini bosing"],
  ["All users", "Все пользователи", "Barcha foydalanuvchilar"],
  ["Reset password", "Сбросить пароль", "Parolni tiklash"],
  ["blocked", "заблокирован", "bloklangan"],
  ["Block", "Заблокировать", "Bloklash"],
  ["Unblock", "Разблокировать", "Blokdan chiqarish"],
  ["Temporary password", "Временный пароль", "Vaqtinchalik parol"],
  ["Recipe", "Рецепт", "Retsept"],
  ["Source", "Источник", "Manba"],
  ["Step clips", "Клипы шагов", "Qadam kliplari"],
  ["Rating", "Оценка", "Baho"],
  ["built-in", "встроенный", "o'rnatilgan"],
  ["edited", "изменён", "tahrirlangan"],
  ["Added by users", "Добавлены пользователями", "Foydalanuvchilar qo'shgan"],
  ["Edited", "Изменённые", "Tahrirlangan"],
  ["Without photo", "Без фото", "Rasmsiz"],
  ["Without YouTube link", "Без ссылки YouTube", "YouTube havolasisiz"],
  ["Filter recipes", "Фильтр рецептов", "Retseptlarni filtrlash"],
  ["What moderators may do", "Что могут модераторы", "Moderatorlar nima qila oladi"],
  ["Save rights", "Сохранить права", "Huquqlarni saqlash"],
  ["Moderator rights saved", "Права модераторов сохранены", "Moderator huquqlari saqlandi"],
  ["No moderators yet", "Модераторов пока нет", "Hozircha moderatorlar yo'q"],
  ["Announcement banner", "Баннер объявления", "E'lon banneri"],
  ["Save banner", "Сохранить баннер", "Bannerni saqlash"],
  ["Banner saved", "Баннер сохранён", "Banner saqlandi"],
  ["Registration", "Регистрация", "Ro'yxatdan o'tish"],
  ["Allow new people to sign up", "Разрешить регистрацию новых людей", "Yangi odamlarga ro'yxatdan o'tishga ruxsat berish"],
  ["Text", "Текст", "Matn"],
  ["When", "Когда", "Qachon"],
  ["Who", "Кто", "Kim"],
  ["What", "Что", "Nima"],
  ["Details", "Подробности", "Tafsilotlar"],
  ["Nothing has happened yet", "Пока ничего не произошло", "Hozircha hech narsa bo'lmagan"],
  ["Send an email to users", "Отправить письмо пользователям", "Foydalanuvchilarga xat yuborish"],
  ["Subject", "Тема", "Mavzu"],
  ["Message", "Сообщение", "Xabar"],
  ["e.g. 5 new Uzbek recipes", "например, 5 новых узбекских рецептов", "masalan, 5 ta yangi o'zbek retsepti"],
  ["Write your news here. Links like https://... become clickable", "Напишите новость здесь. Ссылки вида https://... станут кликабельными", "Yangilikni shu yerga yozing. https://... kabi havolalar bosiladigan bo'ladi"],
  ["Send to", "Кому", "Kimga"],
  ["Users with a verified email", "Пользователи с подтверждённой почтой", "Pochtasi tasdiqlangan foydalanuvchilar"],
  ["All users with an email", "Все пользователи с почтой", "Pochtasi bor barcha foydalanuvchilar"],
  ["Only me (test", "Только мне (тест", "Faqat menga (sinov"],
  ["Send email", "Отправить письмо", "Xat yuborish"],
  ["Every email starts with the person's name and ends with an unsubscribe link", "Каждое письмо начинается с имени человека и заканчивается ссылкой для отписки", "Har bir xat odamning ismi bilan boshlanib, obunadan chiqish havolasi bilan tugaydi"],
  ["People who unsubscribed or are blocked never get it", "Отписавшиеся и заблокированные его не получат", "Obunadan chiqqanlar va bloklanganlar uni olmaydi"],
  ["unsubscribed", "отписались", "obunadan chiqqan"],
  ["no email", "без почты", "pochtasiz"],
  ["Emails are sent one by one in the background; the free Brevo plan allows 300 per day", "Письма отправляются по одному в фоне; бесплатный тариф Brevo позволяет 300 в день", "Xatlar fonda birma-bir yuboriladi; Brevo'ning bepul tarifi kuniga 300 taga ruxsat beradi"],
  ["Please write a subject and a message", "Напишите тему и сообщение", "Mavzu va xabarni yozing"],
  ["Send this email", "Отправить это письмо", "Bu xatni yuborasizmi"],
  ["recipient(s", "получател(ь/ей", "qabul qiluvchi"],
  ["Emails cannot be taken back once sent", "Отправленные письма нельзя вернуть", "Yuborilgan xatlarni qaytarib bo'lmaydi"],

  // ---- about
  ["About PantryPal", "О PantryPal", "PantryPal haqida"],
  ["The problem", "Проблема", "Muammo"],
  ["Who it is for", "Для кого", "Kim uchun"],
  ["University students who cook for themselves in dorms and shared flats: tight budget, little time, few ingredients and few tools", "Студенты, которые готовят себе в общежитиях и съёмных квартирах: маленький бюджет, мало времени, мало продуктов и посуды", "Yotoqxona va ijara uylarda o'zi uchun ovqat pishiradigan talabalar: kam byudjet, kam vaqt, kam mahsulot va jihoz"],
  ["How it is built", "Как это устроено", "Qanday qurilgan"],
  ["C++ concepts used", "Использованные концепции C++", "Ishlatilgan C++ tushunchalari"],
  ["Photo and video credits", "Авторы фото и видео", "Rasm va video mualliflari"],
  ["Team Byte Bites", "Команда Byte Bites", "Byte Bites jamoasi"],
  ["Member", "Участник", "A'zo"],
  ["Student ID", "Студ. билет", "Talaba ID"],
  ["Leads", "Отвечает за", "Mas'ul"],
  ["Feature", "Функция", "Funksiya"],
  ["C++ concepts", "Концепции C++", "C++ tushunchalari"],
  ["Where", "Где", "Qayerda"],
  ["Dish", "Блюдо", "Taom"],
  ["Author", "Автор", "Muallif"],
  ["License", "Лицензия", "Litsenziya"],
  ["Loading credits", "Загрузка списка авторов", "Mualliflar yuklanmoqda"],

  // ---- messages from the C++ server
  ["Wrong username or password", "Неверное имя пользователя или пароль", "Foydalanuvchi nomi yoki parol noto'g'ri"],
  ["Please enter your username and password", "Введите имя пользователя и пароль", "Foydalanuvchi nomi va parolni kiriting"],
  ["This account has been blocked. Contact the site owner", "Этот аккаунт заблокирован. Свяжитесь с владельцем сайта", "Bu hisob bloklangan. Sayt egasiga murojaat qiling"],
  ["That username is already taken", "Это имя пользователя уже занято", "Bu foydalanuvchi nomi band"],
  ["An account with this email already exists. Log in instead", "Аккаунт с этой почтой уже есть. Войдите в него", "Bu pochta bilan hisob mavjud. Unga kiring"],
  ["Another account already uses this email", "Эта почта уже используется другим аккаунтом", "Bu pochtadan boshqa hisob foydalanmoqda"],
  ["Please enter a valid email address, like name@gmail.com", "Введите корректный адрес, например name@gmail.com", "To'g'ri manzil kiriting, masalan name@gmail.com"],
  ["Username must have at least 3 characters", "Имя пользователя — минимум 3 символа", "Foydalanuvchi nomi kamida 3 ta belgi bo'lishi kerak"],
  ["Username may only use letters a-z, digits and _ (no spaces", "В имени пользователя можно использовать только a-z, цифры и _ (без пробелов", "Foydalanuvchi nomida faqat a-z, raqamlar va _ bo'lishi mumkin (bo'shliqsiz"],
  ["Username must start with a letter", "Имя пользователя должно начинаться с буквы", "Foydalanuvchi nomi harf bilan boshlanishi kerak"],
  ["Password must have at least 8 characters", "Пароль — минимум 8 символов", "Parol kamida 8 ta belgi bo'lishi kerak"],
  ["Password must contain at least one letter and one digit", "Пароль должен содержать хотя бы одну букву и одну цифру", "Parolda kamida bitta harf va bitta raqam bo'lishi kerak"],
  ["Password must not contain your username", "Пароль не должен содержать имя пользователя", "Parolda foydalanuvchi nomi bo'lmasligi kerak"],
  ["Your current password is wrong", "Текущий пароль неверный", "Joriy parol noto'g'ri"],
  ["The new password must be different from the old one", "Новый пароль должен отличаться от старого", "Yangi parol eskisidan farq qilishi kerak"],
  ["That is already your email address", "Это уже ваш адрес почты", "Bu allaqachon sizning pochtangiz"],
  ["We sent the link again. Check your inbox (and the spam folder", "Мы отправили ссылку ещё раз. Проверьте входящие (и папку «Спам»", "Havolani qayta yubordik. Kiruvchi xatlarni (va Spam papkasini) tekshiring"],
  ["Please wait a minute before asking for another email", "Подождите минуту, прежде чем запросить ещё одно письмо", "Yana xat so'rashdan oldin bir daqiqa kuting"],
  ["Your email address is already verified", "Ваша почта уже подтверждена", "Pochtangiz allaqachon tasdiqlangan"],
  ["If an account with a verified email exists, we sent it a link to choose a new password", "Если есть аккаунт с подтверждённой почтой, мы отправили на неё ссылку для нового пароля", "Agar tasdiqlangan pochtali hisob bo'lsa, unga yangi parol uchun havola yubordik"],
  ["This link has expired or was already used. Ask for a new one", "Срок ссылки истёк или она уже использована. Запросите новую", "Havola muddati o'tgan yoki ishlatilgan. Yangisini so'rang"],
  ["Please enter your email address or username", "Введите почту или имя пользователя", "Pochta yoki foydalanuvchi nomini kiriting"],
  ["Please type an ingredient name", "Введите название продукта", "Mahsulot nomini yozing"],
  ["That item is not in your pantry", "Этого продукта нет в вашем списке", "Bu mahsulot ro'yxatingizda yo'q"],
  ["Expiry date must look like 2026-12-31", "Дата должна выглядеть так: 2026-12-31", "Sana shunday bo'lishi kerak: 2026-12-31"],
  ["Recipe not found", "Рецепт не найден", "Retsept topilmadi"],
  ["No recipes match your pantry and filters yet", "Пока нет рецептов под ваши продукты и фильтры", "Hozircha mahsulotlaringiz va filtrlaringizga mos retsept yo'q"],
  ["Please log in first", "Сначала войдите", "Avval tizimga kiring"],
  ["Request from another website was blocked", "Запрос с другого сайта заблокирован", "Boshqa saytdan kelgan so'rov bloklandi"],
  ["New sign-ups are closed at the moment", "Регистрация сейчас закрыта", "Hozircha ro'yxatdan o'tish yopiq"],
  ["Google sign-in failed", "Не удалось войти через Google", "Google orqali kirib bo'lmadi"],
  ["Could not reach Google. Please try again", "Не удалось связаться с Google. Попробуйте ещё раз", "Google bilan bog'lanib bo'lmadi. Qayta urinib ko'ring"],
  ["Server error. Please try again", "Ошибка сервера. Попробуйте ещё раз", "Server xatosi. Qayta urinib ko'ring"],
  ["Upload failed: no connection to the server", "Загрузка не удалась: нет связи с сервером", "Yuklab bo'lmadi: server bilan aloqa yo'q"],
  ["Thanks", "Спасибо", "Rahmat"],
];

// Builds the look-up tables once: exact texts, and patterns for texts with {0}, {1}...
const I18N = (() => {
  const column = LANGUAGES.indexOf(LANG);
  const exact = new Map();
  const patterns = [];
  for (const row of PHRASES) {
    const [english] = row;
    const translated = row[column] || english;
    exact.set(english, translated);
    if (english.includes("{0}")) {
      // "Showing {0} of {1} recipes" -> /^Showing (.+?) of (.+?) recipes$/
      const source = english.replace(/[.*+?^$()|[\]\\]/g, "\\$&").replace(/\{(\d)\}/g, "(.+?)");
      patterns.push({ re: new RegExp(`^${source}$`), order: [...english.matchAll(/\{(\d)\}/g)].map((m) => Number(m[1])), out: translated });
    }
  }
  return { exact, patterns };
})();

// Splits "🧺 Pick ingredients." into ["🧺 ", "Pick ingredients", "."] so emoji and end punctuation are kept.
function splitCore(text) {
  const m = /^([^\p{L}]*)([\s\S]*?)([^\p{L}]*)$/u.exec(text);
  return m ? [m[1], m[2], m[3]] : ["", text, ""];
}

// Returns the translation of one piece of interface text, or null if we do not know it.
function translateText(text) {
  if (LANG === "en" || !text || !/\p{L}/u.test(text)) return null;
  const [before, core, after] = splitCore(text);
  const key = core.replace(/\s+/g, " ");
  let result = I18N.exact.get(key);
  if (result === undefined && /\d/.test(key)) {
    for (const p of I18N.patterns) {
      const m = p.re.exec(key);
      if (!m) continue;
      const values = {};
      p.order.forEach((index, i) => { values[index] = m[i + 1]; });
      result = p.out.replace(/\{(\d)\}/g, (_, i) => values[i] ?? "");
      break;
    }
  }
  return result === undefined ? null : before + result + after;
}

// t("Showing {0} of {1} recipes", 5, 78): used in app.js where a text is built with numbers in it.
function t(text, ...values) {
  let result = translateText(text);
  if (result === null) result = text.startsWith("cat:") ? text.slice(4).replace(/^./, (c) => c.toUpperCase()) : text;
  return result.replace(/\{(\d)\}/g, (_, i) => (values[i] !== undefined ? values[i] : `{${i}}`));
}

// Translates every text and placeholder / tooltip inside 'root'.
const SKIP_TAGS = new Set(["SCRIPT", "STYLE", "TEXTAREA", "CODE", "INPUT"]);
function translatePage(root) {
  if (LANG === "en" || !root) return;
  if (root.nodeType === Node.TEXT_NODE) {
    const parent = root.parentElement;
    if (parent && !SKIP_TAGS.has(parent.tagName) && !parent.closest("[translate=no]")) {
      const translated = translateText(root.nodeValue);
      if (translated !== null && translated !== root.nodeValue) root.nodeValue = translated;
    }
    return;
  }
  if (root.nodeType !== Node.ELEMENT_NODE) return;
  const elements = [root, ...root.querySelectorAll("[placeholder], [title], [aria-label]")];
  for (const el of elements) {
    if (el.closest("[translate=no]")) continue;
    for (const attr of ["placeholder", "title", "aria-label"]) {
      const value = el.getAttribute && el.getAttribute(attr);
      if (!value) continue;
      const translated = translateText(value);
      if (translated !== null) el.setAttribute(attr, translated);
    }
  }
  if (SKIP_TAGS.has(root.tagName)) return;
  const walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT);
  const texts = [];
  while (walker.nextNode()) texts.push(walker.currentNode);
  texts.forEach(translatePage);
}

// Whatever app.js draws later (pages, toasts, menus) is translated as soon as it appears.
if (LANG !== "en") {
  const startTranslating = () => {
    translatePage(document.body);
    new MutationObserver((changes) => {
      for (const change of changes) change.addedNodes.forEach(translatePage);
    }).observe(document.body, { childList: true, subtree: true });
  };
  if (document.body) startTranslating();
  else document.addEventListener("DOMContentLoaded", startTranslating);
}

// The EN / RU / UZ picker in the top bar. Changing it reloads the page in the new language.
document.addEventListener("DOMContentLoaded", () => {
  const select = document.getElementById("lang-select");
  if (!select) return;
  select.value = LANG;
  select.addEventListener("change", () => {
    try { localStorage.setItem("pp-lang", select.value); } catch { /* storage blocked: only this page */ }
    location.reload();
  });
});
