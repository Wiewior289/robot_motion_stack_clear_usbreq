pluginManagement {
    repositories {
        google()
        mavenCentral()
        gradlePluginPortal()
    }
}

dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories {
        google()
        mavenCentral()
    }
}

rootProject.name = "robot-motion-android"

include(":usb_probe")
project(":usb_probe").projectDir =
    file("../integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe")

include(":android_imu_probe")
project(":android_imu_probe").projectDir =
    file("../modules/android_imu_probe")

include(":robot_motion_payload")
project(":robot_motion_payload").projectDir =
    file("../modules/robot_motion_payload")

include(":motion_probe")
project(":motion_probe").projectDir =
    file("../integrations/ANDROID_MOTION_PROBE/app")
