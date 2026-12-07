#include "onnx_fp16_converter.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unordered_set>

namespace OnnxFp16Converter
{
namespace
{
// ONNX TensorProto.DataType enum values (onnx.proto3)
constexpr uint64_t kDataTypeFloat = 1;
constexpr uint64_t kDataTypeFloat16 = 10;

// ONNX AttributeProto.AttributeType enum values (onnx.proto3)
constexpr uint64_t kAttrFloat = 1;
constexpr uint64_t kAttrInt = 2;
constexpr uint64_t kAttrTensor = 4;
constexpr uint64_t kAttrGraph = 5;
constexpr uint64_t kAttrFloats = 6;
constexpr uint64_t kAttrTensors = 9;
constexpr uint64_t kAttrGraphs = 10;
constexpr uint64_t kAttrTypeProto = 13;

// Protobuf wire types
constexpr uint32_t kWireVarint = 0;
constexpr uint32_t kWire64Bit = 1;
constexpr uint32_t kWireBytes = 2;
constexpr uint32_t kWire32Bit = 5;

constexpr const char* kStampKey = "aivision_dml_fp16_v1";

struct ProtoField
{
    uint32_t fieldNumber = 0;
    uint32_t wireType = 0;
    uint64_t varintVal = 0;
    uint32_t fixed32Val = 0;
    const uint8_t* bytesPtr = nullptr;
    size_t bytesLen = 0;
    const uint8_t* rawFieldBegin = nullptr;
    size_t rawFieldLen = 0;
};

struct ProtoReader
{
    const uint8_t* cur = nullptr;
    const uint8_t* end = nullptr;

    ProtoReader(const uint8_t* data, size_t len) noexcept
        : cur(data), end(data + len)
    {
    }

    bool eof() const noexcept { return cur >= end; }

    bool readVarint(uint64_t& out) noexcept
    {
        out = 0;
        int shift = 0;
        while (cur < end && shift < 64)
        {
            const uint8_t byte = *cur++;
            out |= static_cast<uint64_t>(byte & 0x7Fu) << shift;
            if ((byte & 0x80u) == 0)
                return true;
            shift += 7;
        }
        return false;
    }

    bool nextField(ProtoField& f) noexcept
    {
        if (cur >= end)
            return false;
        f = ProtoField{};
        f.rawFieldBegin = cur;
        uint64_t tag = 0;
        if (!readVarint(tag) || tag == 0)
            return false;

        f.fieldNumber = static_cast<uint32_t>(tag >> 3);
        f.wireType = static_cast<uint32_t>(tag & 0x07u);
        if (f.fieldNumber == 0)
            return false;

        switch (f.wireType)
        {
        case kWireVarint:
            if (!readVarint(f.varintVal))
                return false;
            break;
        case kWire64Bit:
            if (static_cast<size_t>(end - cur) < 8)
                return false;
            cur += 8;
            break;
        case kWireBytes:
        {
            uint64_t len = 0;
            if (!readVarint(len) || len > static_cast<uint64_t>(end - cur))
                return false;
            f.bytesPtr = cur;
            f.bytesLen = static_cast<size_t>(len);
            cur += f.bytesLen;
            break;
        }
        case kWire32Bit:
            if (static_cast<size_t>(end - cur) < 4)
                return false;
            std::memcpy(&f.fixed32Val, cur, 4);
            cur += 4;
            break;
        default:
            return false;
        }

        f.rawFieldLen = static_cast<size_t>(cur - f.rawFieldBegin);
        return true;
    }
};

void writeVarint(std::vector<uint8_t>& out, uint64_t val)
{
    while (val >= 0x80u)
    {
        out.push_back(static_cast<uint8_t>((val & 0x7Fu) | 0x80u));
        val >>= 7;
    }
    out.push_back(static_cast<uint8_t>(val));
}

void writeTag(std::vector<uint8_t>& out, uint32_t fieldNumber, uint32_t wireType)
{
    writeVarint(out, (static_cast<uint64_t>(fieldNumber) << 3) | wireType);
}

void writeVarintField(std::vector<uint8_t>& out, uint32_t fieldNumber, uint64_t val)
{
    writeTag(out, fieldNumber, kWireVarint);
    writeVarint(out, val);
}

void writeBytesField(std::vector<uint8_t>& out, uint32_t fieldNumber, const void* data, size_t len)
{
    writeTag(out, fieldNumber, kWireBytes);
    writeVarint(out, len);
    if (len > 0 && data != nullptr)
    {
        const auto* p = static_cast<const uint8_t*>(data);
        out.insert(out.end(), p, p + len);
    }
}

void writeRawField(std::vector<uint8_t>& out, const ProtoField& f)
{
    out.insert(out.end(), f.rawFieldBegin, f.rawFieldBegin + f.rawFieldLen);
}

std::string fieldToString(const ProtoField& f)
{
    return std::string(reinterpret_cast<const char*>(f.bytesPtr), f.bytesLen);
}

bool readValueInfoElemTypeAndName(const uint8_t* data, size_t len, std::string& outName, uint64_t& outElemType)
{
    outName.clear();
    outElemType = 0;
    ProtoReader r(data, len);
    ProtoField f;
    while (r.nextField(f))
    {
        if (f.fieldNumber == 1 && f.wireType == kWireBytes)
        {
            outName = fieldToString(f);
        }
        else if (f.fieldNumber == 2 && f.wireType == kWireBytes) // TypeProto
        {
            ProtoReader tr(f.bytesPtr, f.bytesLen);
            ProtoField tf;
            while (tr.nextField(tf))
            {
                if (tf.fieldNumber == 1 && tf.wireType == kWireBytes) // TypeProto.Tensor
                {
                    ProtoReader ttr(tf.bytesPtr, tf.bytesLen);
                    ProtoField ttf;
                    while (ttr.nextField(ttf))
                    {
                        if (ttf.fieldNumber == 1 && ttf.wireType == kWireVarint)
                            outElemType = ttf.varintVal;
                    }
                }
            }
        }
    }
    return r.eof();
}

bool convertTypeProto(const uint8_t* data, size_t len, std::vector<uint8_t>& out)
{
    ProtoReader r(data, len);
    ProtoField f;
    while (r.nextField(f))
    {
        if (f.fieldNumber == 1 && f.wireType == kWireBytes) // tensor_type (TypeProto.Tensor)
        {
            std::vector<uint8_t> sub;
            ProtoReader tr(f.bytesPtr, f.bytesLen);
            ProtoField tf;
            while (tr.nextField(tf))
            {
                if (tf.fieldNumber == 1 && tf.wireType == kWireVarint && tf.varintVal == kDataTypeFloat)
                    writeVarintField(sub, 1, kDataTypeFloat16);
                else
                    writeRawField(sub, tf);
            }
            if (!tr.eof())
                return false;
            writeBytesField(out, 1, sub.data(), sub.size());
        }
        else if ((f.fieldNumber == 4 || f.fieldNumber == 9) && f.wireType == kWireBytes) // sequence_type / optional_type
        {
            std::vector<uint8_t> sub;
            ProtoReader sr(f.bytesPtr, f.bytesLen);
            ProtoField sf;
            while (sr.nextField(sf))
            {
                if (sf.fieldNumber == 1 && sf.wireType == kWireBytes)
                {
                    std::vector<uint8_t> inner;
                    if (!convertTypeProto(sf.bytesPtr, sf.bytesLen, inner))
                        return false;
                    writeBytesField(sub, 1, inner.data(), inner.size());
                }
                else
                {
                    writeRawField(sub, sf);
                }
            }
            if (!sr.eof())
                return false;
            writeBytesField(out, f.fieldNumber, sub.data(), sub.size());
        }
        else
        {
            writeRawField(out, f);
        }
    }
    return r.eof();
}

bool convertValueInfoProto(
    const uint8_t* data,
    size_t len,
    const std::unordered_set<std::string>& keepFp32,
    std::vector<uint8_t>& out)
{
    std::string name;
    uint64_t elemType = 0;
    if (!readValueInfoElemTypeAndName(data, len, name, elemType))
        return false;

    if (!name.empty() && keepFp32.count(name) > 0)
    {
        out.insert(out.end(), data, data + len);
        return true;
    }

    ProtoReader r(data, len);
    ProtoField f;
    while (r.nextField(f))
    {
        if (f.fieldNumber == 2 && f.wireType == kWireBytes)
        {
            std::vector<uint8_t> typeBytes;
            if (!convertTypeProto(f.bytesPtr, f.bytesLen, typeBytes))
                return false;
            writeBytesField(out, 2, typeBytes.data(), typeBytes.size());
        }
        else
        {
            writeRawField(out, f);
        }
    }
    return r.eof();
}

std::vector<uint8_t> buildFp16TensorFromFloats(const float* vals, size_t count, bool oneDimVector)
{
    std::vector<uint8_t> t;
    if (oneDimVector)
        writeVarintField(t, 1, count); // dims = [count]
    writeVarintField(t, 2, kDataTypeFloat16);
    std::vector<uint16_t> halfs(count);
    for (size_t i = 0; i < count; ++i)
        halfs[i] = floatToHalfBits(vals[i]);
    writeBytesField(t, 9, halfs.data(), halfs.size() * sizeof(uint16_t));
    return t;
}

bool convertTensorProto(
    const uint8_t* data,
    size_t len,
    bool checkKeepSet,
    const std::unordered_set<std::string>& keepFp32,
    std::vector<uint8_t>& out,
    size_t& convertedCounter,
    bool& outExternalUnsupported)
{
    uint64_t dataType = 0;
    uint64_t dataLocation = 0;
    std::string name;
    const uint8_t* rawDataPtr = nullptr;
    size_t rawDataLen = 0;
    std::vector<float> floatValues;

    {
        ProtoReader r(data, len);
        ProtoField f;
        while (r.nextField(f))
        {
            if (f.fieldNumber == 2 && f.wireType == kWireVarint)
                dataType = f.varintVal;
            else if (f.fieldNumber == 8 && f.wireType == kWireBytes)
                name = fieldToString(f);
            else if (f.fieldNumber == 9 && f.wireType == kWireBytes)
            {
                rawDataPtr = f.bytesPtr;
                rawDataLen = f.bytesLen;
            }
            else if (f.fieldNumber == 14 && f.wireType == kWireVarint)
                dataLocation = f.varintVal;
            else if (f.fieldNumber == 4) // float_data
            {
                if (f.wireType == kWire32Bit)
                {
                    float v = 0.0f;
                    std::memcpy(&v, &f.fixed32Val, 4);
                    floatValues.push_back(v);
                }
                else if (f.wireType == kWireBytes)
                {
                    if (f.bytesLen % 4 != 0)
                        return false;
                    const size_t n = f.bytesLen / 4;
                    const size_t old = floatValues.size();
                    floatValues.resize(old + n);
                    if (n > 0)
                        std::memcpy(floatValues.data() + old, f.bytesPtr, f.bytesLen);
                }
            }
        }
        if (!r.eof())
            return false;
    }

    if (dataLocation == 1)
    {
        outExternalUnsupported = true;
        return false;
    }

    if (dataType != kDataTypeFloat || (checkKeepSet && !name.empty() && keepFp32.count(name) > 0))
    {
        out.insert(out.end(), data, data + len);
        return true;
    }

    std::vector<uint16_t> halfBuf;
    if (rawDataPtr != nullptr)
    {
        if (rawDataLen % 4 != 0)
            return false;
        const size_t count = rawDataLen / 4;
        halfBuf.resize(count);
        for (size_t i = 0; i < count; ++i)
        {
            float v = 0.0f;
            std::memcpy(&v, rawDataPtr + i * 4, 4);
            halfBuf[i] = floatToHalfBits(v);
        }
    }
    else
    {
        halfBuf.resize(floatValues.size());
        for (size_t i = 0; i < floatValues.size(); ++i)
            halfBuf[i] = floatToHalfBits(floatValues[i]);
    }

    ProtoReader r(data, len);
    ProtoField f;
    while (r.nextField(f))
    {
        if (f.fieldNumber == 2 || f.fieldNumber == 4 || f.fieldNumber == 9)
            continue;
        writeRawField(out, f);
    }
    writeVarintField(out, 2, kDataTypeFloat16);
    writeBytesField(out, 9, halfBuf.data(), halfBuf.size() * sizeof(uint16_t));
    ++convertedCounter;
    return true;
}

bool convertAttributeProto(
    const uint8_t* data,
    size_t len,
    const std::string& opType,
    bool keepNodeOutputFp32,
    std::vector<uint8_t>& out,
    size_t& convertedCounter,
    bool& outExternalUnsupported,
    bool& outSawValueAttr)
{
    std::string attrName;
    uint64_t attrType = 0;
    uint64_t intVal = 0;
    float floatVal = 0.0f;
    std::vector<float> floatsList;

    {
        ProtoReader r(data, len);
        ProtoField f;
        while (r.nextField(f))
        {
            if (f.fieldNumber == 1 && f.wireType == kWireBytes)
                attrName = fieldToString(f);
            else if (f.fieldNumber == 20 && f.wireType == kWireVarint)
                attrType = f.varintVal;
            else if (f.fieldNumber == 3 && f.wireType == kWireVarint)
                intVal = f.varintVal;
            else if (f.fieldNumber == 2 && f.wireType == kWire32Bit)
                std::memcpy(&floatVal, &f.fixed32Val, 4);
            else if (f.fieldNumber == 7)
            {
                if (f.wireType == kWire32Bit)
                {
                    float v = 0.0f;
                    std::memcpy(&v, &f.fixed32Val, 4);
                    floatsList.push_back(v);
                }
                else if (f.wireType == kWireBytes && f.bytesLen % 4 == 0)
                {
                    const size_t n = f.bytesLen / 4;
                    const size_t old = floatsList.size();
                    floatsList.resize(old + n);
                    if (n > 0)
                        std::memcpy(floatsList.data() + old, f.bytesPtr, f.bytesLen);
                }
            }
        }
        if (!r.eof())
            return false;
    }

    if (attrName == "value")
        outSawValueAttr = true;

    if (keepNodeOutputFp32)
    {
        out.insert(out.end(), data, data + len);
        return true;
    }

    // Constant(value_float / value_floats) -> Constant(value = FLOAT16 TensorProto)
    if (opType == "Constant" && attrName == "value_float" && attrType == kAttrFloat)
    {
        const std::string newName = "value";
        writeBytesField(out, 1, newName.data(), newName.size());
        writeVarintField(out, 20, kAttrTensor);
        auto tensorBytes = buildFp16TensorFromFloats(&floatVal, 1, false);
        writeBytesField(out, 5, tensorBytes.data(), tensorBytes.size());
        ++convertedCounter;
        return true;
    }
    if (opType == "Constant" && attrName == "value_floats" && attrType == kAttrFloats)
    {
        const std::string newName = "value";
        writeBytesField(out, 1, newName.data(), newName.size());
        writeVarintField(out, 20, kAttrTensor);
        auto tensorBytes = buildFp16TensorFromFloats(floatsList.data(), floatsList.size(), true);
        writeBytesField(out, 5, tensorBytes.data(), tensorBytes.size());
        ++convertedCounter;
        return true;
    }

    const bool convertTensorAttr =
        ((opType == "Constant" || opType == "ConstantOfShape") && attrName == "value" && attrType == kAttrTensor);
    const bool convertCastTo =
        (opType == "Cast" && attrName == "to" && attrType == kAttrInt && intVal == kDataTypeFloat);
    const bool convertDtypeAttr =
        ((opType == "EyeLike" || opType == "RandomNormal" || opType == "RandomNormalLike" ||
          opType == "RandomUniform" || opType == "RandomUniformLike") &&
         attrName == "dtype" && attrType == kAttrInt && intVal == kDataTypeFloat);
    const bool convertTypeProtoAttr = (attrType == kAttrTypeProto);

    if (!convertTensorAttr && !convertCastTo && !convertDtypeAttr && !convertTypeProtoAttr)
    {
        out.insert(out.end(), data, data + len);
        return true;
    }

    std::unordered_set<std::string> emptyKeep;
    ProtoReader r(data, len);
    ProtoField f;
    while (r.nextField(f))
    {
        if (convertTensorAttr && f.fieldNumber == 5 && f.wireType == kWireBytes)
        {
            std::vector<uint8_t> tBytes;
            if (!convertTensorProto(f.bytesPtr, f.bytesLen, false, emptyKeep, tBytes, convertedCounter, outExternalUnsupported))
                return false;
            writeBytesField(out, 5, tBytes.data(), tBytes.size());
        }
        else if ((convertCastTo || convertDtypeAttr) && f.fieldNumber == 3 && f.wireType == kWireVarint)
        {
            writeVarintField(out, 3, kDataTypeFloat16);
        }
        else if (convertTypeProtoAttr && f.fieldNumber == 14 && f.wireType == kWireBytes)
        {
            std::vector<uint8_t> tpBytes;
            if (!convertTypeProto(f.bytesPtr, f.bytesLen, tpBytes))
                return false;
            writeBytesField(out, 14, tpBytes.data(), tpBytes.size());
        }
        else
        {
            writeRawField(out, f);
        }
    }
    return r.eof();
}

bool convertNodeProto(
    const uint8_t* data,
    size_t len,
    const std::unordered_set<std::string>& keepFp32,
    std::vector<uint8_t>& out,
    size_t& convertedCounter,
    bool& outExternalUnsupported)
{
    std::string opType;
    bool keepNodeOutputFp32 = false;
    {
        ProtoReader r(data, len);
        ProtoField f;
        while (r.nextField(f))
        {
            if (f.fieldNumber == 4 && f.wireType == kWireBytes)
                opType = fieldToString(f);
            else if (f.fieldNumber == 2 && f.wireType == kWireBytes)
            {
                std::string outName = fieldToString(f);
                if (!outName.empty() && keepFp32.count(outName) > 0)
                    keepNodeOutputFp32 = true;
            }
        }
        if (!r.eof())
            return false;
    }

    bool sawValueAttr = false;
    ProtoReader r(data, len);
    ProtoField f;
    while (r.nextField(f))
    {
        if (f.fieldNumber == 5 && f.wireType == kWireBytes)
        {
            std::vector<uint8_t> attrBytes;
            if (!convertAttributeProto(
                    f.bytesPtr, f.bytesLen, opType, keepNodeOutputFp32,
                    attrBytes, convertedCounter, outExternalUnsupported, sawValueAttr))
                return false;
            writeBytesField(out, 5, attrBytes.data(), attrBytes.size());
        }
        else
        {
            writeRawField(out, f);
        }
    }
    if (!r.eof())
        return false;

    // ConstantOfShape with no explicit 'value' defaults to FLOAT 0.0f in ONNX spec -> set explicit FLOAT16 0.0h
    if (opType == "ConstantOfShape" && !keepNodeOutputFp32 && !sawValueAttr)
    {
        const float zero = 0.0f;
        std::vector<uint8_t> attrBytes;
        const std::string vName = "value";
        writeBytesField(attrBytes, 1, vName.data(), vName.size());
        writeVarintField(attrBytes, 20, kAttrTensor);
        auto tensorBytes = buildFp16TensorFromFloats(&zero, 1, true);
        writeBytesField(attrBytes, 5, tensorBytes.data(), tensorBytes.size());
        writeBytesField(out, 5, attrBytes.data(), attrBytes.size());
        ++convertedCounter;
    }

    return true;
}

ConvertResult convertGraphProto(
    const uint8_t* data,
    size_t len,
    std::vector<uint8_t>& outGraph)
{
    ConvertResult res;

    struct NodeSummary
    {
        std::string opType;
        std::vector<std::string> inputs;
        std::vector<std::string> outputs;
    };

    std::vector<NodeSummary> nodes;
    std::unordered_set<std::string> graphInputNames;
    bool sawAnyInput = false;
    bool allInputsFp16 = true;
    bool anyInputFp32 = false;

    // Pass 1: inspect inputs, initializers, and operator constraints
    {
        ProtoReader r(data, len);
        ProtoField f;
        while (r.nextField(f))
        {
            if (f.fieldNumber == 11 && f.wireType == kWireBytes) // input (ValueInfoProto)
            {
                std::string inName;
                uint64_t elemType = 0;
                if (!readValueInfoElemTypeAndName(f.bytesPtr, f.bytesLen, inName, elemType))
                    return { ConvertStatus::ParseError, "Invalid GraphProto.input", 0 };
                if (!inName.empty())
                    graphInputNames.insert(inName);
                sawAnyInput = true;
                if (elemType != kDataTypeFloat16)
                    allInputsFp16 = false;
                if (elemType == kDataTypeFloat)
                    anyInputFp32 = true;
            }
            else if (f.fieldNumber == 15 && f.wireType == kWireBytes) // sparse_initializer
            {
                return { ConvertStatus::UnsupportedModel, "Sparse initializers are not supported for FP16 auto-conversion.", 0 };
            }
            else if (f.fieldNumber == 1 && f.wireType == kWireBytes) // node (NodeProto)
            {
                NodeSummary ns;
                ProtoReader nr(f.bytesPtr, f.bytesLen);
                ProtoField nf;
                while (nr.nextField(nf))
                {
                    if (nf.fieldNumber == 1 && nf.wireType == kWireBytes)
                        ns.inputs.push_back(fieldToString(nf));
                    else if (nf.fieldNumber == 2 && nf.wireType == kWireBytes)
                        ns.outputs.push_back(fieldToString(nf));
                    else if (nf.fieldNumber == 4 && nf.wireType == kWireBytes)
                        ns.opType = fieldToString(nf);
                    else if (nf.fieldNumber == 5 && nf.wireType == kWireBytes)
                    {
                        ProtoReader ar(nf.bytesPtr, nf.bytesLen);
                        ProtoField af;
                        while (ar.nextField(af))
                        {
                            if (af.fieldNumber == 20 && af.wireType == kWireVarint &&
                                (af.varintVal == kAttrGraph || af.varintVal == kAttrGraphs || af.varintVal == kAttrTensors))
                            {
                                return { ConvertStatus::UnsupportedModel, "Subgraph attributes are skipped for FP16 auto-conversion.", 0 };
                            }
                        }
                    }
                }
                if (!nr.eof())
                    return { ConvertStatus::ParseError, "Invalid NodeProto", 0 };

                if (ns.opType == "NonMaxSuppression" ||
                    ns.opType == "DynamicQuantizeLinear" ||
                    ns.opType == "QLinearConv" ||
                    ns.opType == "QuantizeLinear" ||
                    ns.opType == "DequantizeLinear")
                {
                    return { ConvertStatus::UnsupportedModel, "Operator " + ns.opType + " stays in native precision.", 0 };
                }

                nodes.push_back(std::move(ns));
            }
        }
        if (!r.eof())
            return { ConvertStatus::ParseError, "Malformed GraphProto", 0 };
    }

    if (sawAnyInput && allInputsFp16)
        return { ConvertStatus::AlreadyFp16, "Model is already FP16.", 0 };
    if (!anyInputFp32)
        return { ConvertStatus::UnsupportedModel, "Model does not have FP32 graph inputs.", 0 };

    // Remove initializers from graphInputNames so real runtime inputs are distinguished
    {
        ProtoReader r(data, len);
        ProtoField f;
        while (r.nextField(f))
        {
            if (f.fieldNumber == 5 && f.wireType == kWireBytes)
            {
                ProtoReader tr(f.bytesPtr, f.bytesLen);
                ProtoField tf;
                while (tr.nextField(tf))
                {
                    if (tf.fieldNumber == 8 && tf.wireType == kWireBytes)
                        graphInputNames.erase(fieldToString(tf));
                }
            }
        }
    }

    // Seed tensors that ONNX spec requires to remain tensor(float): Resize.scales (input[2]), Upsample.scales (input[1])
    std::unordered_set<std::string> keepFp32;
    for (const auto& n : nodes)
    {
        if (n.opType == "Resize" && n.inputs.size() > 2 && !n.inputs[2].empty())
            keepFp32.insert(n.inputs[2]);
        else if (n.opType == "Upsample" && n.inputs.size() > 1 && !n.inputs[1].empty())
            keepFp32.insert(n.inputs[1]);
    }

    // Propagate keepFp32 backward through any dynamic scale calculation subgraph (stopping at Cast or runtime graph inputs)
    bool changed = true;
    while (changed)
    {
        changed = false;
        for (const auto& n : nodes)
        {
            bool anyOutKeep = false;
            for (const auto& o : n.outputs)
            {
                if (!o.empty() && keepFp32.count(o) > 0)
                {
                    anyOutKeep = true;
                    break;
                }
            }
            if (!anyOutKeep)
                continue;

            for (const auto& o : n.outputs)
            {
                if (!o.empty() && keepFp32.insert(o).second)
                    changed = true;
            }
            if (n.opType != "Cast")
            {
                for (const auto& in : n.inputs)
                {
                    if (!in.empty() && graphInputNames.count(in) == 0 && keepFp32.insert(in).second)
                        changed = true;
                }
            }
        }
    }

    // Pass 2: emit transformed GraphProto
    outGraph.reserve(len / 2 + 65536);
    size_t convertedTensors = 0;
    bool externalUnsupported = false;

    ProtoReader r(data, len);
    ProtoField f;
    while (r.nextField(f))
    {
        if (f.fieldNumber == 5 && f.wireType == kWireBytes) // initializer
        {
            std::vector<uint8_t> tBytes;
            if (!convertTensorProto(f.bytesPtr, f.bytesLen, true, keepFp32, tBytes, convertedTensors, externalUnsupported))
            {
                if (externalUnsupported)
                    return { ConvertStatus::UnsupportedModel, "External tensor data is not supported for inline FP16 cache.", 0 };
                return { ConvertStatus::ParseError, "Failed converting initializer TensorProto", 0 };
            }
            writeBytesField(outGraph, 5, tBytes.data(), tBytes.size());
        }
        else if ((f.fieldNumber == 11 || f.fieldNumber == 12 || f.fieldNumber == 13) && f.wireType == kWireBytes) // input / output / value_info
        {
            std::vector<uint8_t> viBytes;
            if (!convertValueInfoProto(f.bytesPtr, f.bytesLen, keepFp32, viBytes))
                return { ConvertStatus::ParseError, "Failed converting ValueInfoProto", 0 };
            writeBytesField(outGraph, f.fieldNumber, viBytes.data(), viBytes.size());
        }
        else if (f.fieldNumber == 1 && f.wireType == kWireBytes) // node
        {
            std::vector<uint8_t> nBytes;
            if (!convertNodeProto(f.bytesPtr, f.bytesLen, keepFp32, nBytes, convertedTensors, externalUnsupported))
            {
                if (externalUnsupported)
                    return { ConvertStatus::UnsupportedModel, "External Constant tensor is not supported.", 0 };
                return { ConvertStatus::ParseError, "Failed converting NodeProto", 0 };
            }
            writeBytesField(outGraph, 1, nBytes.data(), nBytes.size());
        }
        else
        {
            writeRawField(outGraph, f);
        }
    }

    res.status = ConvertStatus::Converted;
    res.convertedTensors = convertedTensors;
    res.detail = "Converted " + std::to_string(convertedTensors) + " FP32 tensors to FP16.";
    return res;
}

std::string formatSourceStamp(uint64_t fileSize, int64_t writeTicks)
{
    char buf[64]{};
    std::snprintf(buf, sizeof(buf), "%016llx:%016llx",
        static_cast<unsigned long long>(fileSize),
        static_cast<unsigned long long>(static_cast<uint64_t>(writeTicks)));
    return std::string(buf);
}

void appendModelMetadataProp(std::vector<uint8_t>& modelBytes, const std::string& key, const std::string& value)
{
    std::vector<uint8_t> entry;
    writeBytesField(entry, 1, key.data(), key.size());
    writeBytesField(entry, 2, value.data(), value.size());
    writeBytesField(modelBytes, 14, entry.data(), entry.size()); // ModelProto.metadata_props = 14
}

bool cacheFileMatchesStamp(const std::filesystem::path& cachePath, const std::string& expectedStamp)
{
    std::error_code ec;
    const auto cacheSize = std::filesystem::file_size(cachePath, ec);
    if (ec || cacheSize < 128)
        return false;

    std::ifstream ifs(cachePath, std::ios::binary);
    if (!ifs)
        return false;

    const size_t tailBytes = static_cast<size_t>(std::min<uintmax_t>(cacheSize, 256));
    ifs.seekg(static_cast<std::streamoff>(cacheSize - tailBytes), std::ios::beg);
    std::string tail(tailBytes, '\0');
    if (!ifs.read(&tail[0], static_cast<std::streamsize>(tailBytes)))
        return false;

    return tail.find(kStampKey) != std::string::npos &&
           tail.find(expectedStamp) != std::string::npos;
}

} // namespace

uint16_t floatToHalfBits(float value) noexcept
{
    uint32_t fbits = 0;
    std::memcpy(&fbits, &value, sizeof(float));

    const uint32_t sign = (fbits >> 16) & 0x8000u;
    const uint32_t absBits = fbits & 0x7FFFFFFFu;

    if (absBits >= 0x7F800000u)
    {
        // Preserve NaN vs +/-Inf
        return static_cast<uint16_t>(sign | (absBits > 0x7F800000u ? 0x7E00u : 0x7C00u));
    }

    // Clamp finite overflow (> 65504.0f) to max finite FP16 (+/-65504.0) so large biases/masks never turn into Inf/NaN
    if (absBits >= 0x477FE000u)
    {
        return static_cast<uint16_t>(sign | 0x7BFFu);
    }

    // Subnormal / underflow (< 2^-14)
    if (absBits < 0x38800000u)
    {
        if (absBits < 0x33000000u)
            return static_cast<uint16_t>(sign);

        const uint32_t mant = (absBits & 0x007FFFFFu) | 0x00800000u;
        const uint32_t totalShift = 126u - (absBits >> 23);
        const uint32_t lsb = (mant >> totalShift) & 1u;
        const uint32_t roundAdd = (1u << (totalShift - 1u)) - 1u + lsb;
        return static_cast<uint16_t>(sign | ((mant + roundAdd) >> totalShift));
    }

    // Normal half with IEEE-754 round-to-nearest-even
    uint32_t rebiased = absBits - 0x38000000u;
    const uint32_t lsb = (rebiased >> 13) & 1u;
    rebiased += 0x00000FFFu + lsb;
    return static_cast<uint16_t>(sign | (rebiased >> 13));
}

float halfBitsToFloat(uint16_t h) noexcept
{
    const uint32_t sign = static_cast<uint32_t>(h & 0x8000u) << 16;
    uint32_t exp = (h >> 10) & 0x1Fu;
    uint32_t mant = h & 0x03FFu;
    uint32_t bits = 0;
    if (exp == 0)
    {
        if (mant != 0)
        {
            exp = 127 - 15 + 1;
            while ((mant & 0x0400u) == 0)
            {
                mant <<= 1;
                --exp;
            }
            mant &= 0x03FFu;
            bits = sign | (exp << 23) | (mant << 13);
        }
        else
        {
            bits = sign;
        }
    }
    else if (exp == 0x1Fu)
    {
        bits = sign | 0x7F800000u | (mant << 13);
    }
    else
    {
        bits = sign | ((exp + (127 - 15)) << 23) | (mant << 13);
    }
    float out = 0.0f;
    std::memcpy(&out, &bits, sizeof(float));
    return out;
}

ConvertResult convertModelMemory(
    const uint8_t* srcData,
    size_t srcSize,
    std::vector<uint8_t>& outFp16Model)
{
    outFp16Model.clear();
    if (!srcData || srcSize == 0)
        return { ConvertStatus::ParseError, "Empty ONNX buffer.", 0 };

    ProtoReader r(srcData, srcSize);
    ProtoField f;
    bool sawGraph = false;
    ConvertResult graphRes{ ConvertStatus::ParseError, "ModelProto contains no graph.", 0 };

    outFp16Model.reserve(srcSize / 2 + 65536);
    while (r.nextField(f))
    {
        if (f.fieldNumber == 25 && f.wireType == kWireBytes) // ModelProto.functions
        {
            return { ConvertStatus::UnsupportedModel, "Model-local FunctionProto is skipped for FP16 auto-conversion.", 0 };
        }
        if (f.fieldNumber == 7 && f.wireType == kWireBytes) // ModelProto.graph
        {
            sawGraph = true;
            std::vector<uint8_t> newGraph;
            graphRes = convertGraphProto(f.bytesPtr, f.bytesLen, newGraph);
            if (graphRes.status != ConvertStatus::Converted)
            {
                outFp16Model.clear();
                return graphRes;
            }
            writeBytesField(outFp16Model, 7, newGraph.data(), newGraph.size());
        }
        else
        {
            writeRawField(outFp16Model, f);
        }
    }

    if (!r.eof())
    {
        outFp16Model.clear();
        return { ConvertStatus::ParseError, "Malformed ONNX ModelProto.", 0 };
    }
    if (!sawGraph)
    {
        outFp16Model.clear();
        return graphRes;
    }

    return graphRes;
}

std::string getOrCreateFp16CacheFile(
    const std::string& modelPath,
    bool* outUsedFp16Cache,
    bool* outBuiltNow,
    std::string* outMessage)
{
    if (outUsedFp16Cache) *outUsedFp16Cache = false;
    if (outBuiltNow) *outBuiltNow = false;

    std::error_code ec;
    const std::filesystem::path srcPath = std::filesystem::u8path(modelPath);
    if (!std::filesystem::exists(srcPath, ec) || ec)
        return modelPath;

    // If user explicitly picked a .dml_fp16 file, use it directly
    if (srcPath.extension() == ".dml_fp16")
    {
        if (outUsedFp16Cache) *outUsedFp16Cache = true;
        return modelPath;
    }

    const uint64_t srcSize = static_cast<uint64_t>(std::filesystem::file_size(srcPath, ec));
    if (ec || srcSize == 0)
        return modelPath;

    const auto srcMtime = std::filesystem::last_write_time(srcPath, ec);
    if (ec)
        return modelPath;

    const int64_t srcTicks = static_cast<int64_t>(srcMtime.time_since_epoch().count());
    const std::string stamp = formatSourceStamp(srcSize, srcTicks);

    std::filesystem::path cachePath = srcPath;
    cachePath += ".dml_fp16";

    if (cacheFileMatchesStamp(cachePath, stamp))
    {
        if (outUsedFp16Cache) *outUsedFp16Cache = true;
        if (outMessage) *outMessage = "Loaded cached FP16 model: " + cachePath.u8string();
        return cachePath.u8string();
    }

    std::ifstream ifs(srcPath, std::ios::binary);
    if (!ifs)
        return modelPath;

    std::vector<uint8_t> srcBytes(static_cast<size_t>(srcSize));
    if (!ifs.read(reinterpret_cast<char*>(srcBytes.data()), static_cast<std::streamsize>(srcSize)))
        return modelPath;
    ifs.close();

    std::vector<uint8_t> fp16Bytes;
    ConvertResult res = convertModelMemory(srcBytes.data(), srcBytes.size(), fp16Bytes);
    if (res.status != ConvertStatus::Converted || fp16Bytes.empty())
    {
        if (outMessage) *outMessage = res.detail;
        return modelPath;
    }

    appendModelMetadataProp(fp16Bytes, kStampKey, stamp);

    std::filesystem::path tmpPath = cachePath;
    tmpPath += ".tmp";
    {
        std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
        if (!ofs || !ofs.write(reinterpret_cast<const char*>(fp16Bytes.data()), static_cast<std::streamsize>(fp16Bytes.size())))
        {
            std::filesystem::remove(tmpPath, ec);
            if (outMessage) *outMessage = "Failed writing FP16 cache file.";
            return modelPath;
        }
    }

    std::filesystem::rename(tmpPath, cachePath, ec);
    if (ec)
    {
        std::filesystem::remove(cachePath, ec);
        ec.clear();
        std::filesystem::rename(tmpPath, cachePath, ec);
        if (ec)
        {
            std::filesystem::remove(tmpPath, ec);
            return modelPath;
        }
    }

    if (outUsedFp16Cache) *outUsedFp16Cache = true;
    if (outBuiltNow) *outBuiltNow = true;
    if (outMessage) *outMessage = res.detail;
    return cachePath.u8string();
}

} // namespace OnnxFp16Converter
