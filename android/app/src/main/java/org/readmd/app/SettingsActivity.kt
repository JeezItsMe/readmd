package org.readmd.app

import android.app.Activity
import android.app.AlertDialog
import android.os.Bundle
import android.view.Gravity
import android.view.View
import android.view.ViewGroup.LayoutParams.MATCH_PARENT
import android.view.ViewGroup.LayoutParams.WRAP_CONTENT
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.Switch
import android.widget.TextView
import android.widget.Toast

class SettingsActivity : Activity() {

    private lateinit var prefs: Prefs
    private lateinit var design: Theme

    override fun onCreate(savedInstanceState: Bundle?) {
        prefs = Prefs(this)
        design = Core.theme(prefs.isDark())
        applyTheme(design.dark)
        super.onCreate(savedInstanceState)

        val text = design.colors[Colors.TEXT]
        val list = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        val bar = bar(design)
        bar.addView(iconButton(R.drawable.ic_back, R.string.back, text) { finish() })
        bar.addView(label(getString(R.string.settings), 18f, text).apply { setPadding(dp(8), 0, 0, 0) })
        list.addView(bar)

        choice(list, R.string.theme, R.array.themes, { prefs.theme }) {
            prefs.theme = it
            recreate()
        }
        textSize(list)
        choice(list, R.string.font, R.array.fonts, { prefs.font }) { prefs.font = it }
        toggle(list, R.string.keep_screen_on, prefs.keepScreenOn) { prefs.keepScreenOn = it }
        toggle(list, R.string.remember_place, prefs.rememberPlace) { prefs.rememberPlace = it }
        row(list, R.string.clear_recent) {
            prefs.clearRecents()
            Toast.makeText(this, R.string.cleared, Toast.LENGTH_SHORT).show()
        }
        row(list, R.string.default_title) { DefaultApp.choose(this) }
        row(list, R.string.feedback_title) { Feedback.show(this, Feedback.FEEDBACK) }
        row(list, R.string.problem_title) { Feedback.show(this, Feedback.PROBLEM) }
        row(list, R.string.about) {
            val version = packageManager.getPackageInfo(packageName, 0).versionName
            AlertDialog.Builder(this)
                .setTitle(R.string.app_name)
                .setMessage(getString(R.string.about_text, version))
                .setPositiveButton(android.R.string.ok, null)
                .setNeutralButton(R.string.font_license) { _, _ -> showFontLicense() }
                .show()
        }

        val root = ScrollView(this).apply {
            setBackgroundColor(design.colors[Colors.BACKGROUND])
            addView(list)
        }
        keepClearOfSystemBars(root)
        setContentView(root)
    }

    private fun showFontLicense() {
        val license = resources.openRawResource(R.raw.font_license).bufferedReader().use { it.readText() }
        AlertDialog.Builder(this)
            .setTitle(R.string.font_license)
            .setMessage(license)
            .setPositiveButton(android.R.string.ok, null)
            .show()
    }

    /** A line with the setting's name on the left and, optionally, something on the right. */
    private fun row(list: LinearLayout, name: Int, end: View? = null, action: (() -> Unit)? = null) {
        val row = LinearLayout(this).apply {
            gravity = Gravity.CENTER_VERTICAL
            minimumHeight = dp(56)
            setPadding(dp(20), dp(4), dp(16), dp(4))
        }
        row.addView(
            label(getString(name), 16f, design.colors[Colors.TEXT]),
            LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f)
        )
        if (end != null) row.addView(end)
        if (action != null) {
            row.setBackgroundResource(ripple(false))
            row.setOnClickListener { action() }
        }
        list.addView(row, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT))
    }

    private fun choice(list: LinearLayout, name: Int, options: Int, current: () -> Int, save: (Int) -> Unit) {
        val names = resources.getStringArray(options)
        val value = label(names[current()], 15f, design.colors[Colors.MUTED])
        row(list, name, value) {
            AlertDialog.Builder(this)
                .setTitle(name)
                .setSingleChoiceItems(names, current()) { dialog, which ->
                    dialog.dismiss()
                    value.text = names[which]
                    save(which)
                }
                .show()
        }
    }

    private fun textSize(list: LinearLayout) {
        val value: TextView = label(prefs.textSize.toString(), 16f, design.colors[Colors.TEXT]).apply {
            gravity = Gravity.CENTER
            minWidth = dp(40)
        }
        fun step(text: String, by: Int) = label(text, 18f, design.colors[Colors.ACCENT]).apply {
            gravity = Gravity.CENTER
            minWidth = dp(48)
            minHeight = dp(48)
            setBackgroundResource(ripple(true))
            setOnClickListener {
                prefs.textSize += by
                value.text = prefs.textSize.toString()
            }
        }
        val controls = LinearLayout(this).apply { gravity = Gravity.CENTER_VERTICAL }
        controls.addView(step("A−", -1))
        controls.addView(value)
        controls.addView(step("A+", 1))
        row(list, R.string.text_size, controls)
    }

    private fun toggle(list: LinearLayout, name: Int, on: Boolean, save: (Boolean) -> Unit) {
        val switch = Switch(this).apply {
            isChecked = on
            contentDescription = getString(name)
            setOnCheckedChangeListener { _, checked -> save(checked) }
        }
        row(list, name, switch) { switch.toggle() }
    }
}
