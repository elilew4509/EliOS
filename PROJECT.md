# EliOS Project Specification: Custom Linux Tablet Operating System for iPad Air (1st Generation)

## 1. Project Overview

**Operating system name: EliOS** (use this exact capitalization in all branding, documentation, and user-facing text).

Develop EliOS, a custom, lightweight, Linux-based tablet operating system designed specifically for the **2013 Apple iPad Air (1st generation)**.

The objective is to transform the iPad into a fully functional Linux tablet with an original, purpose-built user experience comparable in concept to iPadOS.

This is intended to be a genuine operating-system engineering project, not simply a Linux installation with a custom theme.

The project should eventually have:
- Its own tablet-oriented graphical interface.
- A custom home screen and application launcher.
- Touch-first navigation and gesture controls.
- A custom settings and control-center application.
- Application management and multitasking.
- System-level services and configuration tools.
- A consistent visual identity and design language.
- A lightweight, optimized Linux foundation.
- The ability to run existing Linux applications where hardware and resource limitations permit.
- Custom applications designed specifically for the operating system.

The long-term objective is an independently branded, polished tablet OS that can potentially be distributed as an open-source project.

**Important architectural principle:** Initially build on an existing Linux kernel and hardware-support ecosystem. Do not attempt to write a new kernel from scratch. Prioritize the user-space operating system, tablet interface, application framework, and hardware integration.

---

## 2. Target Hardware

### Device

Apple iPad Air (1st generation), released in 2013.

| Component | Specification |
|---|---|
| Device | iPad Air 1 |
| Board identifier | J71 |
| Model identifier | iPad4,1 |
| Connectivity | Wi-Fi only |
| Processor | Apple A7 |
| CPU architecture | ARM64 |
| GPU | PowerVR G6430 |
| RAM | 1 GB |
| Internal storage | 32 GB |
| Display | 9.7-inch Retina |
| Resolution | 2048 × 1536 |
| Current installed firmware | iOS 12.5.8 |

### Hardware constraints

The hardware is severely resource-constrained by modern standards.

Design decisions must account for:
- Only 1 GB of RAM.
- Limited internal storage.
- An older ARM64 processor.
- Limited GPU driver availability.
- Potentially incomplete hardware acceleration.
- Battery and thermal constraints.
- Older touchscreen and wireless hardware.
- Limited availability of upstream Linux drivers for Apple-specific hardware.

The OS must prioritize low memory usage, efficient CPU utilization, and minimal background services.

The 32 GB storage capacity requires careful partition planning and a compact base installation.

---

## 3. Existing Linux Projects and Hardware Foundation

Investigate and leverage existing projects before implementing new hardware support.

### Primary project: Orchard Linux

Website: https://orchardlinux.org/

GitHub: https://github.com/OrchardLinux/orchard

Device documentation:
https://orchardlinux.org/devices/ipad-air-wi-fi/

Orchard Linux is the primary starting point for investigating Linux support on this device.

Its documented iPad Air compatibility information reports support for several important components, including touchscreen, Wi-Fi, Bluetooth, audio, charging, and battery functionality.

GPU acceleration remains a significant limitation.

Do not assume that all compatibility information remains current. Verify the latest documentation, repositories, installation instructions, and device-specific status before making implementation decisions.

### Additional project: Hoolock Linux

Documentation:
https://github.com/HoolockLinux/docs

Investigate Hoolock as an alternative source of A7-specific Linux support, kernel development information, and device compatibility research.

### Existing desktop project

Investigate Orchard's Omarchy A project:

https://github.com/OrchardLinux/omarchy-a

Determine whether any of its components can be reused or adapted for the custom tablet interface.

### Important requirement

Do not unnecessarily duplicate existing engineering work.

Before implementing a driver, boot component, kernel modification, or system service:
1. Investigate whether it already exists.
2. Check whether it supports the exact iPad model.
3. Examine its license.
4. Evaluate its stability.
5. Determine whether it can be reused.
6. Document any required modifications.

---

## 4. Operating System Architecture

The OS should be organized into six primary architectural layers.

### Layer 1: Tablet Shell

The primary user-facing environment.

Components:
- Home screen.
- Application launcher.
- Application dock.
- Multitasking interface.
- Notification center.
- Control center.
- Navigation gestures.
- Application switching.
- Quick settings.
- Lock screen, if practical.

This should be developed as an original tablet-oriented interface rather than adapting a traditional desktop interface without modification.

### Layer 2: Application Framework

Provides a consistent environment for applications.

Responsibilities:
- Application launching.
- Application lifecycle management.
- Application permissions.
- Window and screen management.
- Application configuration.
- Inter-application communication.
- Consistent UI components.

### Layer 3: System Services

Provides background operating-system functionality.

Services should include:
- Networking.
- Wi-Fi management.
- Bluetooth management.
- Audio management.
- Battery monitoring.
- Charging status.
- Display brightness.
- Power management.
- Storage management.
- System notifications.
- Application management.

### Layer 4: Graphics and Input

Responsible for the display and user interaction.

Components:
- Display management.
- Wayland compositor.
- Touchscreen input.
- Gesture recognition.
- Window management.
- Screen rotation.
- UI rendering.
- Hardware acceleration where available.

### Layer 5: Linux Kernel

Use an existing A7-compatible Linux kernel port.

Responsibilities:
- Process scheduling.
- Memory management.
- Hardware communication.
- Device drivers.
- Power management.
- Filesystem support.
- Networking.

Avoid maintaining an independent kernel fork unless necessary.

### Layer 6: Hardware

Target the existing Apple A7 hardware and its associated peripherals.

Prioritize compatibility with the actual iPad Air Wi-Fi model.

---

## 5. Proposed Software Stack

These are initial technology preferences, not immutable requirements. Research compatibility with the A7 platform before committing to specific versions.

| Component | Preferred technology |
|---|---|
| Hardware support | Orchard Linux |
| Kernel | Existing A7-compatible Linux kernel |
| Base distribution | Alpine Linux, subject to compatibility testing |
| Init system | OpenRC |
| Display protocol | Wayland |
| Compositor | wlroots-based compositor |
| UI framework | Qt 6 / QML, subject to ARM compatibility |
| Application logic | C++ |
| System utilities | C and Python |
| Application interfaces | QML |
| Package management | APK, if Alpine is selected |
| Version control | Git |
| Build tooling | GCC, Clang, Python, Make, CMake |
| Architecture | ARM64 |

### Base distribution selection

Alpine Linux is the initial preference because of its lightweight design.

However, compare Alpine against Arch-based and Debian-based alternatives before finalizing the base system.

Evaluate:
- Memory consumption.
- Package availability.
- ARM64 support.
- Compatibility with Orchard.
- Qt availability.
- Kernel compatibility.
- Update reliability.
- Ease of building custom images.

The final distribution should be selected based on actual compatibility, not preference alone.

### UI framework

Qt/QML is the preferred interface framework.

Use:
- QML for interface layouts and animations.
- C++ for performance-sensitive functionality.
- Python for development utilities and suitable system scripts.

Because the device has only 1 GB of RAM and may lack GPU acceleration, evaluate Qt 6 performance carefully.

Consider Qt 5 or a more lightweight alternative if Qt 6 is impractical.

---

## 6. User Experience and Interface Requirements

The OS must be designed specifically for touchscreen interaction.

A traditional desktop interface is not sufficient.

### Design principles

- Minimalist.
- Modern.
- Clean.
- Responsive.
- Consistent.
- Touch-first.
- Resource-efficient.
- Highly customizable.

Avoid unnecessarily complex animations and visual effects.

### Required interface components

#### Home screen
- Application grid.
- Application dock.
- Status indicators.
- Optional widgets.
- Search.
- Customizable layout.

#### Multitasking
- Application overview.
- Application switching.
- Window management.
- Background application handling.

#### Control center
- Wi-Fi.
- Bluetooth.
- Brightness.
- Volume.
- Battery information.
- Screen rotation.
- Other quick settings.

#### Settings
- Display configuration.
- Wi-Fi configuration.
- Bluetooth configuration.
- Audio configuration.
- Battery information.
- Storage management.
- Appearance and themes.
- Application management.
- System information.
- Developer settings.

#### Navigation gestures

Initial gesture concepts:

| Gesture | Action |
|---|---|
| Swipe upward from bottom | Return home |
| Swipe upward and hold | Open multitasking |
| Swipe inward from edge | Back |
| Swipe downward from top | Open notifications/control center |

These are initial design requirements. Gestures must be configurable and must not conflict with application interactions.

---

## 7. Application Ecosystem

The OS should support two application categories.

### A. Existing Linux applications

Support compatible ARM64 Linux applications wherever practical.

Do not promise compatibility with every desktop Linux application.

The application environment should provide a consistent way to launch and manage supported applications.

### B. Custom native applications

Develop original applications designed around the tablet interface.

Potential initial applications:

1. Settings.
2. File manager.
3. Terminal.
4. Web browser.
5. System monitor.
6. Text editor.
7. Image viewer.
8. Calculator.
9. Package manager interface.

Applications should share a consistent design language and UI component library.

---

## 8. Performance and Resource Requirements

The OS must be optimized for the following hardware constraints:

- 1 GB RAM.
- Apple A7 CPU.
- 32 GB internal storage.
- Limited GPU support.
- Battery-powered operation.

Priorities:

1. Minimize idle RAM consumption.
2. Avoid unnecessary background services.
3. Minimize boot time.
4. Keep the UI responsive.
5. Minimize storage consumption.
6. Reduce unnecessary CPU usage.
7. Implement sensible application lifecycle management.
8. Avoid excessive memory allocation.
9. Handle low-memory situations gracefully.

Performance should be measured rather than assumed.

Maintain benchmarks for:
- Idle RAM usage.
- Boot time.
- Application startup time.
- UI responsiveness.
- CPU utilization.
- Storage consumption.
- Battery consumption.

The system should remain usable even without GPU acceleration.

---

## 9. Development Environment

Primary development machine:
- Current OS: Nobara Linux (Fedora-based).
- Planned alternative: Ubuntu.

The development environment does not need to be Ubuntu-specific.

Use the distribution that provides the most reliable compatibility with Orchard's development tools.

Preferred development tools:
- Git.
- GitHub.
- GCC.
- Clang.
- Python 3.
- CMake.
- Make.
- ARM64 cross-compilation tools.
- Podman or compatible container tooling.
- QEMU where applicable.
- Serial/debugging tools where supported.

Windows laptop:
- Device backup.
- Recovery utilities.
- iTunes if necessary.
- Secondary device-management workstation.

Linux PC:
- Main development environment.
- Kernel investigation.
- Compilation.
- Cross-compilation.
- Image building.
- Testing and debugging.

---

## 10. Development Roadmap

### Phase 1: Research and environment setup

Objectives:
- Understand Orchard Linux architecture.
- Verify exact iPad Air compatibility.
- Review existing kernel support.
- Establish the Linux development environment.
- Configure Git and build dependencies.
- Understand the existing installation and recovery process.

Deliverable:
A working development environment and documented hardware compatibility assessment.

### Phase 2: Initial Linux installation

Objectives:
- Prepare a complete backup of the original iPad.
- Understand the device's boot and partitioning architecture.
- Review the supported installation procedure.
- Establish a Linux boot environment.
- Preserve the ability to return to the original iOS installation.

Deliverable:
A bootable Linux environment on the iPad.

Do not modify boot or storage structures without understanding the recovery procedure.

### Phase 3: Base system development

Objectives:
- Establish the root filesystem.
- Configure system services.
- Configure networking.
- Configure audio.
- Configure display.
- Configure touchscreen.
- Implement system startup.
- Minimize background resource usage.

Deliverable:
A functional lightweight Linux system with basic hardware support.

### Phase 4: Custom tablet shell

Objectives:
- Create the home screen.
- Create the application launcher.
- Implement application switching.
- Implement touch gestures.
- Create the control center.
- Create the notification interface.
- Establish the visual design system.

Deliverable:
A recognizable custom tablet interface.

### Phase 5: System applications

Objectives:
- Build the settings application.
- Build the file manager.
- Build the system monitor.
- Build application management.
- Build the terminal interface.
- Establish application lifecycle management.

Deliverable:
A usable tablet-oriented operating system.

### Phase 6: Hardware and performance optimization

Objectives:
- Investigate GPU acceleration.
- Optimize memory consumption.
- Improve battery life.
- Improve startup time.
- Improve application responsiveness.
- Improve display management.
- Improve power management.

Deliverable:
A stable and optimized OS for the iPad Air.

### Phase 7: Independent distribution

Objectives:
- Establish EliOS project branding.
- Create an installation image.
- Develop an update mechanism.
- Write installation documentation.
- Document hardware compatibility.
- Establish release management.
- Publish the source code if appropriate.

Deliverable:
An independently branded, installable Linux tablet OS.

---

## 11. Important Constraints and Non-Goals

### Constraints

- The target is specifically the first-generation Wi-Fi iPad Air.
- The hardware has only 1 GB of RAM.
- The device has 32 GB of internal storage.
- The GPU may not have usable hardware acceleration.
- Apple-specific hardware may require custom drivers.
- Existing iOS firmware and boot restrictions complicate installation.
- Some hardware components may remain unsupported.
- The project must not assume that standard desktop Linux software will run efficiently.

### Non-goals for the initial development stage

- Writing an entirely new Linux kernel.
- Replacing every Apple hardware driver immediately.
- Supporting multiple iPad models.
- Building a complete application ecosystem before the basic system works.
- Recreating every iPadOS feature.
- Prioritizing visual effects over functionality.
- Making irreversible changes to the device without a verified recovery strategy.

---

## 12. AI Coding Agent Instructions

When assisting with this project, follow these rules:

1. Treat this document as the primary project specification.
2. Research existing projects before proposing custom implementations.
3. Prioritize the exact iPad Air 1 Wi-Fi hardware.
4. Verify compatibility of all proposed software with ARM64.
5. Account for the 1 GB RAM limitation in architectural decisions.
6. Prefer lightweight, maintainable implementations.
7. Do not assume GPU acceleration is available.
8. Do not introduce unnecessary dependencies.
9. Explain significant architectural decisions.
10. Prefer modular, well-documented code.
11. Include build and installation instructions with new components.
12. Keep development and device installation separate.
13. Do not execute destructive installation, partitioning, firmware, or recovery operations without explicit user approval.
14. Preserve a reliable recovery path to the original iOS installation.
15. Clearly distinguish confirmed hardware support from experimental or unverified support.
16. Maintain a development roadmap and record completed milestones.
17. Test components independently wherever possible before integrating them into the OS.

When information is uncertain, research the official documentation and existing source code rather than inventing implementation details.

---

## 13. Definition of Success

The project will be considered successful when the iPad Air can:

- Boot into EliOS.
- Display its own original tablet interface.
- Accept touchscreen input.
- Connect to Wi-Fi.
- Play audio.
- Manage battery and charging.
- Launch and switch between applications.
- Provide functional settings and system controls.
- Run compatible Linux applications.
- Run custom applications.
- Operate reliably within its memory and storage limitations.
- Be updated and maintained independently of iOS.

The ultimate objective is a polished, independent, tablet-first Linux operating system that demonstrates meaningful kernel integration, embedded Linux engineering, systems programming, and original interface development.

**Project philosophy: Build a real operating system, not a Linux desktop disguised as a tablet.**
