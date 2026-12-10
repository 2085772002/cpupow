(function () {
    'use strict';

    const storageKey = 'cpupow.ui-language';
    const dictionaries = { 'zh-TW': window.CP_ZH_TW };
    const options = ['system', 'zh-TW', 'zh-CN'];

    function systemLanguage(languages) {
        for (const language of languages) {
            const tag = String(language).toLowerCase();
            if (/^zh(?:-(?:hant|tw|hk|mo))(?:-|$)/.test(tag)) return 'zh-TW';
            if (/^zh(?:-|$)/.test(tag)) return 'zh-CN';
        }
        return 'zh-CN';
    }

    let preference = 'system';
    try {
        const stored = window.localStorage.getItem(storageKey);
        if (options.includes(stored)) preference = stored;
    } catch (_) {}

    const languages = window.navigator.languages;
    const locale = preference === 'system'
        ? systemLanguage(languages && languages.length ? languages : [window.navigator.language])
        : preference;
    document.documentElement.lang = locale;

    function tr(text) {
        const dictionary = dictionaries[locale];
        return dictionary && Object.prototype.hasOwnProperty.call(dictionary, text)
            ? dictionary[text]
            : text;
    }

    function setPreference(value) {
        if (!options.includes(value)) return false;
        try {
            window.localStorage.setItem(storageKey, value);
            return true;
        } catch (_) {
            return false;
        }
    }

    window.CPText = { locale, preference, tr, setPreference };
})();
