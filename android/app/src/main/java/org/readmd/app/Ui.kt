package org.readmd.app

import android.app.Activity
import android.content.Context
import android.content.res.ColorStateList
import android.graphics.Typeface
import android.os.Build
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.view.WindowInsets
import android.widget.ImageButton
import android.widget.LinearLayout
import android.widget.TextView

fun Context.dp(value: Int) = (value * resources.displayMetrics.density).toInt()

/** Picks the light or dark system theme (for dialogs and menus) before the screen is built. */
fun Activity.applyTheme(dark: Boolean) = setTheme(if (dark) R.style.Theme_ReadMD_Dark else R.style.Theme_ReadMD_Light)

fun Context.label(text: CharSequence, size: Float, color: Int) = TextView(this).apply {
    this.text = text
    setTextSize(TypedValue.COMPLEX_UNIT_SP, size)
    setTextColor(color)
}

fun Context.ripple(borderless: Boolean): Int {
    val value = TypedValue()
    val attr = if (borderless) android.R.attr.selectableItemBackgroundBorderless else android.R.attr.selectableItemBackground
    theme.resolveAttribute(attr, value, true)
    return value.resourceId
}

fun Context.iconButton(icon: Int, description: Int, color: Int, action: (View) -> Unit) = ImageButton(this).apply {
    setImageResource(icon)
    imageTintList = ColorStateList.valueOf(color)
    contentDescription = context.getString(description)
    setBackgroundResource(context.ripple(true))
    setOnClickListener(action)
    layoutParams = LinearLayout.LayoutParams(dp(48), dp(48))
}

/** The bar across the top of a screen. */
fun Context.bar(theme: Theme) = LinearLayout(this).apply {
    orientation = LinearLayout.HORIZONTAL
    gravity = Gravity.CENTER_VERTICAL
    setBackgroundColor(theme.colors[Colors.BACKGROUND])
    setPadding(dp(4), dp(4), dp(4), dp(4))
}

/** Keeps content clear of the status bar, navigation bar, camera cutout and keyboard. */
fun keepClearOfSystemBars(root: View) {
    root.setOnApplyWindowInsetsListener { view, insets ->
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            val bars = insets.getInsets(
                WindowInsets.Type.systemBars() or WindowInsets.Type.displayCutout() or WindowInsets.Type.ime()
            )
            view.setPadding(bars.left, bars.top, bars.right, bars.bottom)
        } else {
            @Suppress("DEPRECATION")
            view.setPadding(
                insets.systemWindowInsetLeft, insets.systemWindowInsetTop,
                insets.systemWindowInsetRight, insets.systemWindowInsetBottom
            )
        }
        insets
    }
}

/** The fonts every ReadMD app uses (core/fonts). */
fun Context.textFont(): Typeface = resources.getFont(R.font.red_hat_text)

fun Context.codeFont(): Typeface = resources.getFont(R.font.red_hat_mono)

fun TextView.bold() = setTypeface(typeface, Typeface.BOLD)
