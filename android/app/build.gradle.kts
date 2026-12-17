plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
}

val releaseNum = run {
    val f = rootProject.file("../NANAMI_RELEASE")
    if (f.exists()) f.readText().trim().toIntOrNull() ?: 3 else 3
}
val nextRel = releaseNum
val ciVersionCode = System.getenv("NANAMI_BROWSER_VERSION_CODE")?.toIntOrNull() ?: (nextRel * 1000)
val ciVersionName = System.getenv("NANAMI_BROWSER_VERSION_NAME")?.takeIf { it.isNotBlank() } ?: "$nextRel.0.0"
val ciBuildLabel = System.getenv("NANAMI_BROWSER_BUILD_LABEL")?.takeIf { it.isNotBlank() } ?: "Release $nextRel"

android {
    namespace = "io.maru.nanamibrowser"
    compileSdk = 35

    defaultConfig {
        applicationId = "io.maru.nanamibrowser"
        minSdk = 26
        targetSdk = 35
        versionCode = ciVersionCode
        versionName = ciVersionName

        buildConfigField("String", "BUILD_LABEL", "\"${ciBuildLabel.replace("\"", "")}\"")

        ndk {
            abiFilters += listOf("arm64-v8a")
        }
    }

    signingConfigs {
        create("release") {
            val ksPath = System.getenv("ANDROID_KEYSTORE_FILE")
            if (!ksPath.isNullOrBlank() && file(ksPath).exists()) {
                storeFile = file(ksPath)
                storePassword = System.getenv("ANDROID_KEYSTORE_PASS") ?: ""
                keyAlias = System.getenv("ANDROID_KEY_ALIAS") ?: "nanamibrowser"
                keyPassword = System.getenv("ANDROID_KEY_PASS") ?: ""
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            val relCfg = signingConfigs.getByName("release")
            signingConfig = if (relCfg.storeFile != null) relCfg else signingConfigs.getByName("debug")
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_21
        targetCompatibility = JavaVersion.VERSION_21
    }

    kotlinOptions {
        jvmTarget = "21"
    }

    buildFeatures {
        compose = true
        buildConfig = true
    }

    packaging {
        jniLibs {
            useLegacyPackaging = true
        }
        resources {
            excludes += "/META-INF/{AL2.0,LGPL2.1}"
        }
    }
}

dependencies {
    implementation(platform("androidx.compose:compose-bom:2024.09.00"))
    implementation("androidx.compose.ui:ui")
    implementation("androidx.compose.ui:ui-graphics")
    implementation("androidx.compose.material3:material3")
    implementation("androidx.compose.material:material-icons-extended")

    implementation("androidx.core:core-ktx:1.15.0")
    implementation("androidx.activity:activity-compose:1.9.3")
    implementation("androidx.lifecycle:lifecycle-runtime-ktx:2.8.7")
    implementation("androidx.webkit:webkit:1.12.1")

    // Built-in yt-dlp + FFmpeg for YouTube / YouTube Music MP4, M4A, and MP3 downloads
    implementation("io.github.junkfood02.youtubedl-android:library:0.18.1")
    implementation("io.github.junkfood02.youtubedl-android:ffmpeg:0.18.1")
}
