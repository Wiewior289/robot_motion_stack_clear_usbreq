plugins {
    id("com.android.application")
}

android {
    namespace = "io.github.wiewior289.robotmotion.motionprobe"
    compileSdk = 36

    defaultConfig {
        applicationId = "io.github.wiewior289.robotmotion.motionprobe"
        minSdk = 24
        targetSdk = 35
        versionCode = 1
        versionName = "0.1.0-imu-probe"
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_11
        targetCompatibility = JavaVersion.VERSION_11
    }

    buildTypes {
        debug {
            isMinifyEnabled = false
        }
        release {
            isMinifyEnabled = false
        }
    }
}

dependencies {
    implementation(project(":android_imu_probe"))
}
