plugins {
    id("com.android.library")
}

android {
    namespace = "io.github.wiewior289.robotmotion.protocol"
    compileSdk = 36

    defaultConfig {
        minSdk = 24
        testInstrumentationRunner = "android.test.InstrumentationTestRunner"
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_11
        targetCompatibility = JavaVersion.VERSION_11
    }
}

dependencies {
    testImplementation("junit:junit:4.13.2")
}
