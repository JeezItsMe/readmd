plugins {
    id("com.android.application")
}

android {
    namespace = "org.readmd.app"
    compileSdk = 36
    ndkVersion = "29.0.14206865"

    defaultConfig {
        applicationId = "org.readmd.app"
        minSdk = 26
        targetSdk = 36
        versionCode = 2
        versionName = "1.1.0"
        ndk {
            abiFilters += listOf("arm64-v8a", "armeabi-v7a", "x86_64")
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.31.6"
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"))
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}

// No dependencies on purpose: only the Android platform and our own core.

// The fonts every ReadMD app uses live in core/fonts. Android wants them as
// resources with lower-case names, so they are copied in during the build.
abstract class CopyFonts : DefaultTask() {
    @get:InputDirectory
    abstract val source: DirectoryProperty

    @get:OutputDirectory
    abstract val output: DirectoryProperty

    @TaskAction
    fun copy() {
        val out = output.get().asFile
        out.deleteRecursively()
        for (file in source.get().asFile.listFiles()!!) {
            val target = when {
                file.name == "OFL.txt" -> "raw/font_license.txt"
                file.extension == "ttf" -> "font/" + file.nameWithoutExtension
                    .replace("RedHat", "red_hat_")
                    .replace("-BoldItalic", "_bold_italic")
                    .replace("-", "_")
                    .lowercase() + ".ttf"
                else -> continue
            }
            file.copyTo(out.resolve(target))
        }
    }
}

androidComponents {
    onVariants { variant ->
        val copy = tasks.register<CopyFonts>("copy${variant.name.replaceFirstChar { it.uppercase() }}Fonts") {
            source.set(rootProject.file("../core/fonts"))
        }
        variant.sources.res?.addGeneratedSourceDirectory(copy, CopyFonts::output)
    }
}
