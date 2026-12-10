plugins {
    id("com.android.application")
}

android {
    namespace = "com.example.stm32usbprobe"
    compileSdk = 36

    defaultConfig {
        applicationId = "io.github.wiewior289.robotmotion.motionprobe"
        minSdk = 24
        targetSdk = 35
        versionCode = 2
        versionName = "0.2.0-imu-usb-motion"
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_11
        targetCompatibility = JavaVersion.VERSION_11
    }

    buildTypes {
        debug { isMinifyEnabled = false }
        release { isMinifyEnabled = false }
    }
}

dependencies {
    implementation(project(":android_imu_probe"))
    implementation(project(":robot_motion_payload"))
    testImplementation("junit:junit:4.13.2")
}
