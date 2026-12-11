@file:Suppress("UnstableApiUsage")

import com.android.build.api.artifact.SingleArtifact

plugins {
    alias(libs.plugins.android.application)
    alias(libs.plugins.kotlin.parcelize)
    alias(libs.plugins.compose.compiler)

    if (System.getProperty("etchdroid.isGPlayFlavor") == "true" || System.getenv("ETCHDROID_ENABLE_SENTRY") == "true") {
        println("EtchDroid: Sentry and Crashlytics enabled")
        alias(libs.plugins.gplay.sentry.kotlin)
        alias(libs.plugins.gplay.sentry.android.gradle)
        alias(libs.plugins.google.gms.google.services)
        alias(libs.plugins.google.firebase.crashlytics)
    } else {
        println("EtchDroid: Sentry and Crashlytics not enabled")
    }
}

// APK standard : ZyperOSInstaller-<variante>.apk
extensions.configure<org.gradle.api.plugins.BasePluginExtension>("base") {
    archivesName.set("ZyperOSInstaller")
}

// Et, après chaque assemble<Variante>, une copie nommée exactement ZyperOSInstaller.apk :
// app/build/outputs/zyper/<variante>/ZyperOSInstaller.apk
androidComponents {
    onVariants { variant ->
        val cap = variant.name.replaceFirstChar { it.uppercase() }
        val copyApk = tasks.register<Copy>("zyperApk$cap") {
            from(variant.artifacts.get(SingleArtifact.APK))
            include("*.apk")
            rename { "ZyperOSInstaller.apk" }
            into(layout.buildDirectory.dir("outputs/zyper/${variant.name}"))
        }
        tasks.matching { it.name == "assemble$cap" }.configureEach { finalizedBy(copyApk) }
    }
}

android {
    val sdkMin = 23
    val sdkTarget = 36

    namespace = "eu.depau.etchdroid"
    compileSdk = sdkTarget

    defaultConfig {
        applicationId = "io.github.jason3x.zyperflasher"
        minSdk = sdkMin
        targetSdk = sdkTarget
        versionCode = 100
        versionName = "1.0.0"
        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
        vectorDrawables {
            useSupportLibrary = true
        }
    }
    buildTypes {
        release {
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro"
            )
        }
        debug {
            isMinifyEnabled = false
            isPseudoLocalesEnabled = true
        }
        create("optimized") {
            // Optimized like release (minify + shrinkResources + proguard) but debug-signed
            // and non-debuggable, so it installs in CI and runs fast on the slow e2e VM.
            initWith(getByName("release"))
            signingConfig = signingConfigs.getByName("debug")
            isDebuggable = false
            isMinifyEnabled = true
            isShrinkResources = true
        }
    }
    flavorDimensions += "store"
    productFlavors {
        create("foss") {
            isDefault = true
            dimension = "store"
            buildConfigField("boolean", "PLAY_STORE", "false")
        }
        create("gplay") {
            dimension = "store"
            // Google Play forbids linking to donations; GitHub release builds opt out with -Petchdroid.githubRelease
            val playStore = !providers.gradleProperty("etchdroid.githubRelease").isPresent
            buildConfigField("boolean", "PLAY_STORE", playStore.toString())
        }
    }
    packaging {
        resources {
            excludes += "META-INF/AL2.0"
            excludes += "META-INF/LGPL2.1"
            excludes += "META-INF/licenses/ASM"
            excludes += "META-INF/libaums_release.kotlin_module"
            excludes += "win32-x86/attach_hotspot_windows.dll"
            excludes += "win32-x86-64/attach_hotspot_windows.dll"
        }
    }
    compileOptions {
        encoding = "UTF-8"
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    buildFeatures {
        compose = true
        buildConfig = true
    }
}

kotlin {
    compilerOptions {
        jvmTarget = org.jetbrains.kotlin.gradle.dsl.JvmTarget.JVM_17
    }
}

dependencies {
    implementation(libs.activity.compose)
    implementation(libs.coil.compose)
    implementation(libs.coil.gif)
    implementation(libs.compose.ui)
    implementation(libs.compose.ui.graphics)
    implementation(libs.compose.ui.tooling.preview)
    implementation(libs.constraintlayout.compose)
    implementation(libs.core.ktx)
    implementation(libs.kotlinx.coroutines.debug)
    implementation(libs.libaums.core)
    // TODO: re-enable once released
    // implementation(libs.libaums.libusbcommunication)
    implementation(libs.lifecycle.runtime.ktx)
    implementation(libs.lifecycle.service)
    implementation(libs.localbroadcastmanager)
    implementation(libs.lottie.compose)
    implementation(libs.material)
    implementation(libs.material.icons.extended)
    implementation(libs.material3)
    implementation(libs.material3.adaptive)
    // ZyperFlasher: décompression .img.xz
    implementation("org.tukaani:xz:1.10")
    implementation(platform(libs.compose.bom))

    "gplayImplementation"(libs.gplay.review)
    "gplayImplementation"(libs.gplay.review.ktx)
    "gplayImplementation"(libs.gplay.sentry.android)
    "gplayImplementation"(libs.gplay.sentry.compose)
    "gplayImplementation"(libs.firebase.crashlytics)

    debugImplementation(libs.compose.ui.test.manifest)
    debugImplementation(libs.compose.ui.tooling)

    androidTestImplementation(libs.compose.ui.test.junit4)
    androidTestImplementation(libs.espresso.core)
    androidTestImplementation(libs.test.runner)
    androidTestImplementation(platform(libs.compose.bom))
    androidTestImplementation(platform(libs.compose.bom))

}

if (System.getProperty("etchdroid.isGPlayFlavor") == "true" || System.getenv("ETCHDROID_ENABLE_SENTRY") == "true") {
    tasks.matching {
        (it.name.startsWith("uploadCrashlyticsMappingFile") || it.name.startsWith("uploadSentryProguardMappings")) &&
                it.name.contains("Optimized")
    }.configureEach { enabled = false }

    // R8 merges classes and rewrites line numbers even with -dontobfuscate: without the mapping,
    // Sentry shows wrong class names (e.g. IntentKt merged into coil.size.Dimension) and lines.
    // The mapping UUID is always embedded; the upload needs SENTRY_AUTH_TOKEN (release lanes).
    @Suppress("UNCHECKED_CAST")
    extensions.getByName("sentry").withGroovyBuilder {
        fun <T : Any> GroovyBuilderScope.prop(name: String) = getProperty(name) as Property<T>
        prop<String>("org").set("etchdroid")
        prop<String>("projectName").set("etchdroid")
        prop<Boolean>("autoUploadProguardMapping")
            .set(providers.environmentVariable("SENTRY_AUTH_TOKEN").isPresent)
        prop<Boolean>("telemetry").set(false)
        // Only the mapping upload is wanted: no bytecode instrumentation (it would swap the
        // image I/O streams for Sentry's) and no extra dependencies.
        getProperty("tracingInstrumentation")!!.withGroovyBuilder { prop<Boolean>("enabled").set(false) }
        getProperty("autoInstallation")!!.withGroovyBuilder { prop<Boolean>("enabled").set(false) }
    }
}
