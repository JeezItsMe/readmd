package org.readmd.app

import android.content.Context
import android.content.res.Configuration
import android.net.Uri
import org.json.JSONArray
import org.json.JSONObject

class Recent(val uri: Uri, val name: String, val time: Long)

/** Settings, recent files and reading positions, all kept on the device. */
class Prefs(private val context: Context) {
    private val store = context.getSharedPreferences("readmd", Context.MODE_PRIVATE)

    var theme: Int
        get() = store.getInt("theme", THEME_SYSTEM)
        set(value) = store.edit().putInt("theme", value).apply()

    var textSize: Int
        get() = store.getInt("textSize", DEFAULT_TEXT_SIZE)
        set(value) = store.edit().putInt("textSize", value.coerceIn(MIN_TEXT_SIZE, MAX_TEXT_SIZE)).apply()

    var font: Int
        get() = store.getInt("font", FONT_SANS)
        set(value) = store.edit().putInt("font", value).apply()

    var askedDefault: Boolean
        get() = store.getBoolean("askedDefault", false)
        set(value) = store.edit().putBoolean("askedDefault", value).apply()

    var printMargin: Int
        get() = store.getInt("printMargin", 20)
        set(value) = store.edit().putInt("printMargin", value).apply()

    var pageNumbers: Boolean
        get() = store.getBoolean("pageNumbers", true)
        set(value) = store.edit().putBoolean("pageNumbers", value).apply()

    var paperSize: String?
        get() = store.getString("paperSize", null)
        set(value) = store.edit().putString("paperSize", value).apply()

    var keepScreenOn: Boolean
        get() = store.getBoolean("keepScreenOn", false)
        set(value) = store.edit().putBoolean("keepScreenOn", value).apply()

    var rememberPlace: Boolean
        get() = store.getBoolean("rememberPlace", true)
        set(value) {
            store.edit().putBoolean("rememberPlace", value).apply()
            if (!value) store.edit().remove("places").apply()
        }

    /** Changes whenever a setting that alters how screens look changes. */
    fun signature() = "$theme/$textSize/$font/$keepScreenOn"

    fun isDark(): Boolean = when (theme) {
        THEME_LIGHT -> false
        THEME_DARK -> true
        else -> context.resources.configuration.uiMode and Configuration.UI_MODE_NIGHT_MASK ==
            Configuration.UI_MODE_NIGHT_YES
    }

    fun recents(): List<Recent> = runCatching {
        val array = JSONArray(store.getString("recents", "[]"))
        List(array.length()) {
            val item = array.getJSONObject(it)
            Recent(Uri.parse(item.getString("uri")), item.getString("name"), item.getLong("time"))
        }
    }.getOrDefault(emptyList())

    fun addRecent(uri: Uri, name: String) = saveRecents(
        listOf(Recent(uri, name, System.currentTimeMillis())) + recents().filter { it.uri != uri }
    )

    fun removeRecent(uri: Uri) = saveRecents(recents().filter { it.uri != uri })

    fun clearRecents() {
        saveRecents(emptyList())
        store.edit().remove("places").apply()
    }

    private fun saveRecents(list: List<Recent>) {
        val array = JSONArray()
        list.take(MAX_RECENTS).forEach {
            array.put(JSONObject().put("uri", it.uri.toString()).put("name", it.name).put("time", it.time))
        }
        store.edit().putString("recents", array.toString()).apply()
    }

    fun place(uri: Uri): Int =
        if (!rememberPlace) 0 else runCatching { JSONObject(store.getString("places", "{}")!!).optInt(uri.toString()) }
            .getOrDefault(0)

    fun setPlace(uri: Uri, block: Int) {
        if (!rememberPlace) return
        val places = runCatching { JSONObject(store.getString("places", "{}")!!) }.getOrDefault(JSONObject())
        if (places.length() > 100) places.remove(places.keys().next())
        store.edit().putString("places", places.put(uri.toString(), block).toString()).apply()
    }

    companion object {
        const val THEME_SYSTEM = 0
        const val THEME_LIGHT = 1
        const val THEME_DARK = 2
        const val FONT_SANS = 0
        const val FONT_SERIF = 1
        const val FONT_MONO = 2
        const val DEFAULT_TEXT_SIZE = 16
        const val MIN_TEXT_SIZE = 10
        const val MAX_TEXT_SIZE = 32
        private const val MAX_RECENTS = 12
    }
}
