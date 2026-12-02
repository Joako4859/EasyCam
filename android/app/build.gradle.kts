plugins {
    id("com.android.application")
}

android {
    namespace = "dev.webcamusb"
    compileSdk = 36
    buildToolsVersion = "36.0.0"

    defaultConfig {
        applicationId = "dev.webcamusb"
        minSdk = 31
        targetSdk = 36
        versionCode = 2
        versionName = "1.1.0"
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}

// Las pruebas del protocolo leen los mismos ejemplos de bytes que las de C++.
tasks.withType<Test>().configureEach {
    val vectors = rootProject.file("../protocol/vectors")
    inputs.dir(vectors)
    systemProperty("wcu.vectors", vectors.absolutePath)
}

dependencies {
    testImplementation("junit:junit:4.13.2")
}
