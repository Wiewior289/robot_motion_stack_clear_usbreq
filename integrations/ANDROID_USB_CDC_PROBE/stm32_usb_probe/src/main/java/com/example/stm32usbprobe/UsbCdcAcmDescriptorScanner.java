package com.example.stm32usbprobe;

import android.hardware.usb.UsbConfiguration;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbDeviceConnection;
import android.hardware.usb.UsbEndpoint;
import android.hardware.usb.UsbConstants;
import android.hardware.usb.UsbInterface;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;

/**
 * Descriptor-driven CDC ACM function discovery.
 *
 * The CDC Union functional descriptor is used to associate one ACM control
 * interface with its CDC Data interface. If the Union descriptor is absent,
 * fallback is allowed only when the configuration contains exactly one
 * unambiguous CDC Data bulk IN/OUT interface.
 */
final class UsbCdcAcmDescriptorScanner {
    interface Logger {
        void log(String message);
    }

    static final class Profile {
        final int configurationIndex;
        final UsbConfiguration configuration;
        final UsbInterface controlInterface;
        final UsbInterface dataInterface;
        final UsbEndpoint bulkIn;
        final UsbEndpoint bulkOut;

        Profile(int configurationIndex, UsbConfiguration configuration,
                UsbInterface controlInterface, UsbInterface dataInterface,
                UsbEndpoint bulkIn, UsbEndpoint bulkOut) {
            this.configurationIndex = configurationIndex;
            this.configuration = configuration;
            this.controlInterface = controlInterface;
            this.dataInterface = dataInterface;
            this.bulkIn = bulkIn;
            this.bulkOut = bulkOut;
        }
    }

    private static final int USB_DT_CONFIG = 0x02;
    private static final int USB_DT_INTERFACE = 0x04;
    private static final int USB_DT_CS_INTERFACE = 0x24;
    private static final int CDC_SUBTYPE_HEADER = 0x00;
    private static final int CDC_SUBTYPE_ACM = 0x02;
    private static final int CDC_SUBTYPE_UNION = 0x06;
    private static final int USB_CLASS_COMM = 0x02;
    private static final int USB_SUBCLASS_ACM = 0x02;
    private static final int USB_CLASS_CDC_DATA = 0x0A;

    private final Logger logger;

    UsbCdcAcmDescriptorScanner(Logger logger) {
        this.logger = logger != null ? logger : message -> { };
    }

    static boolean hasAcmControlSignature(UsbDevice device) {
        if (device == null) return false;
        for (int c = 0; c < device.getConfigurationCount(); c++) {
            UsbConfiguration config = device.getConfiguration(c);
            for (int i = 0; i < config.getInterfaceCount(); i++) {
                UsbInterface iface = config.getInterface(i);
                if (iface.getInterfaceClass() == USB_CLASS_COMM
                        && iface.getInterfaceSubclass() == USB_SUBCLASS_ACM) {
                    return true;
                }
            }
        }
        return device.getDeviceClass() == USB_CLASS_COMM
                && device.getDeviceSubclass() == USB_SUBCLASS_ACM;
    }

    Profile scan(UsbDeviceConnection connection, UsbDevice device) {
        if (connection == null || device == null) {
            throw new IllegalArgumentException("USB connection/device is null");
        }

        List<Profile> profiles = new ArrayList<>();
        for (int configIndex = 0; configIndex < device.getConfigurationCount(); configIndex++) {
            UsbConfiguration config = device.getConfiguration(configIndex);
            DescriptorMap descriptorMap = readConfiguration(connection, configIndex);
            if (descriptorMap == null) continue;

            List<UsbInterface> controls = new ArrayList<>();
            List<UsbInterface> dataInterfaces = new ArrayList<>();
            for (int i = 0; i < config.getInterfaceCount(); i++) {
                UsbInterface iface = config.getInterface(i);
                if (iface.getInterfaceClass() == USB_CLASS_COMM
                        && iface.getInterfaceSubclass() == USB_SUBCLASS_ACM) {
                    if (descriptorMap.headerInterfaces.contains(iface.getId())
                            && descriptorMap.acmInterfaces.contains(iface.getId())) {
                        controls.add(iface);
                    } else {
                        logger.log("Reject ACM interface " + iface.getId()
                                + ": CDC Header or ACM functional descriptor missing");
                    }
                } else if (iface.getInterfaceClass() == USB_CLASS_CDC_DATA
                        && iface.getInterfaceSubclass() == 0
                        && iface.getInterfaceProtocol() == 0) {
                    dataInterfaces.add(iface);
                }
            }

            for (UsbInterface control : controls) {
                int controlNumber = control.getId();
                Set<Integer> unionSlaves = descriptorMap.unionSlaves.get(controlNumber);
                List<UsbInterface> associated = new ArrayList<>();

                if (unionSlaves != null && !unionSlaves.isEmpty()) {
                    for (UsbInterface data : dataInterfaces) {
                        if (unionSlaves.contains(data.getId()) && hasBulkPair(data)) {
                            associated.add(data);
                        }
                    }
                } else {
                    // Conservative fallback for ACM devices with no Union descriptor.
                    for (UsbInterface data : dataInterfaces) {
                        if (hasBulkPair(data)) associated.add(data);
                    }
                }

                List<UsbInterface> uniqueData = uniqueByIdAndAlternate(associated);
                if (uniqueData.size() != 1) {
                    if (!uniqueData.isEmpty()) {
                        logger.log("CDC ACM candidate controlIF=" + controlNumber
                                + " rejected: associated data interfaces=" + uniqueData.size());
                    }
                    continue;
                }

                UsbInterface data = uniqueData.get(0);
                UsbEndpoint in = null;
                UsbEndpoint out = null;
                for (int e = 0; e < data.getEndpointCount(); e++) {
                    UsbEndpoint endpoint = data.getEndpoint(e);
                    if (endpoint.getType() != UsbConstants.USB_ENDPOINT_XFER_BULK
                            || endpoint.getMaxPacketSize() <= 0) continue;
                    if (endpoint.getDirection() == UsbConstants.USB_DIR_IN) {
                        if (in != null) { in = null; break; }
                        in = endpoint;
                    } else if (endpoint.getDirection() == UsbConstants.USB_DIR_OUT) {
                        if (out != null) { out = null; break; }
                        out = endpoint;
                    }
                }
                if (in != null && out != null) {
                    profiles.add(new Profile(configIndex, config, control, data, in, out));
                }
            }
        }

        // De-duplicate profiles emitted by duplicate descriptors for the same function.
        List<Profile> unique = new ArrayList<>();
        Set<String> keys = new HashSet<>();
        for (Profile profile : profiles) {
            String key = profile.configurationIndex + ":" + profile.controlInterface.getId()
                    + ":" + profile.dataInterface.getId()
                    + ":" + profile.dataInterface.getAlternateSetting();
            if (keys.add(key)) unique.add(profile);
        }

        if (unique.isEmpty()) {
            throw new IllegalStateException("No complete CDC ACM control/data function with bulk IN/OUT endpoints");
        }
        if (unique.size() != 1) {
            throw new IllegalStateException("Ambiguous CDC ACM device: " + unique.size()
                    + " complete functions found");
        }

        Profile selected = unique.get(0);
        logger.log("CDC ACM function selected configIndex=" + selected.configurationIndex
                + " controlIF=" + selected.controlInterface.getId()
                + " dataIF=" + selected.dataInterface.getId()
                + " alt=" + selected.dataInterface.getAlternateSetting()
                + " bulkIN=0x" + hex(selected.bulkIn.getAddress())
                + " bulkOUT=0x" + hex(selected.bulkOut.getAddress())
                + " maxPacketIN=" + selected.bulkIn.getMaxPacketSize()
                + " maxPacketOUT=" + selected.bulkOut.getMaxPacketSize());
        return selected;
    }

    private DescriptorMap readConfiguration(UsbDeviceConnection connection, int index) {
        byte[] bytes = new byte[4096];
        int count = connection.controlTransfer(0x80, 0x06, (USB_DT_CONFIG << 8) | index,
                0, bytes, bytes.length, 2000);
        logger.log("GET_DESCRIPTOR CONFIG index=" + index + " result=" + count);
        if (count < 9) return null;

        int headerLength = u8(bytes, 0);
        int descriptorType = u8(bytes, 1);
        int totalLength = u16le(bytes, 2);
        if (headerLength < 9 || descriptorType != USB_DT_CONFIG
                || totalLength < headerLength || totalLength > count) {
            logger.log("Reject malformed CONFIG descriptor index=" + index
                    + " headerLength=" + headerLength + " type=" + descriptorType
                    + " totalLength=" + totalLength + " received=" + count);
            return null;
        }

        DescriptorMap result = new DescriptorMap();
        int activeInterface = -1;
        for (int offset = 0; offset < totalLength;) {
            if (offset + 2 > totalLength) return null;
            int length = u8(bytes, offset);
            int type = u8(bytes, offset + 1);
            if (length < 2 || offset + length > totalLength) {
                logger.log("Reject malformed descriptor offset=" + offset + " length=" + length);
                return null;
            }

            if (type == USB_DT_INTERFACE) {
                if (length < 9) return null;
                activeInterface = u8(bytes, offset + 2);
            } else if (type == USB_DT_CS_INTERFACE && length >= 3 && activeInterface >= 0) {
                int subtype = u8(bytes, offset + 2);
                if (subtype == CDC_SUBTYPE_HEADER) {
                    if (length < 5) return null;
                    result.headerInterfaces.add(activeInterface);
                } else if (subtype == CDC_SUBTYPE_ACM) {
                    if (length < 4) return null;
                    result.acmInterfaces.add(activeInterface);
                } else if (subtype == CDC_SUBTYPE_UNION) {
                    if (length < 5) return null;
                    int master = u8(bytes, offset + 3);
                    if (master != activeInterface) {
                        logger.log("Reject Union descriptor: masterIF=" + master
                                + " but descriptor belongs to IF=" + activeInterface);
                        return null;
                    }
                    Set<Integer> slaves = result.unionSlaves.computeIfAbsent(
                            master, ignored -> new HashSet<>());
                    for (int p = offset + 4; p < offset + length; p++) {
                        slaves.add(u8(bytes, p));
                    }
                }
            }
            offset += length;
        }
        return result;
    }

    private static List<UsbInterface> uniqueByIdAndAlternate(List<UsbInterface> interfaces) {
        List<UsbInterface> result = new ArrayList<>();
        Set<String> keys = new HashSet<>();
        for (UsbInterface iface : interfaces) {
            String key = iface.getId() + ":" + iface.getAlternateSetting();
            if (keys.add(key)) result.add(iface);
        }
        return result;
    }

    private static boolean hasBulkPair(UsbInterface iface) {
        boolean in = false;
        boolean out = false;
        for (int e = 0; e < iface.getEndpointCount(); e++) {
            UsbEndpoint ep = iface.getEndpoint(e);
            if (ep.getType() != UsbConstants.USB_ENDPOINT_XFER_BULK) continue;
            if (ep.getDirection() == UsbConstants.USB_DIR_IN) in = true;
            if (ep.getDirection() == UsbConstants.USB_DIR_OUT) out = true;
        }
        return in && out;
    }

    private static int u8(byte[] bytes, int offset) {
        return bytes[offset] & 0xFF;
    }

    private static int u16le(byte[] bytes, int offset) {
        return u8(bytes, offset) | (u8(bytes, offset + 1) << 8);
    }

    private static String hex(int value) {
        return String.format(java.util.Locale.US, "%02X", value & 0xFF);
    }

    private static final class DescriptorMap {
        final Set<Integer> headerInterfaces = new HashSet<>();
        final Set<Integer> acmInterfaces = new HashSet<>();
        final Map<Integer, Set<Integer>> unionSlaves = new HashMap<>();
    }
}
