#define PHASE2_NO_LOG(...) ((void)0)
#include <stdio.h>
#include <string.h>

#include "xil_printf.h"
#include "xil_types.h"
#include "xstatus.h"
#include "xil_cache.h"
#include "xil_io.h"
#include "xaxidma.h"
#include "xparameters.h"
#include "phase2_waveform_upload.h"

#include "lwip/err.h"
#include "lwip/pbuf.h"
#include "lwip/udp.h"
#include "lwip/ip_addr.h"

/*
 * UDP command port used by the PC GUI / Python test script.
 * Keep the PC and GUI set to this same port.
 */
#define UDP_CMD_PORT        5001U

/*
 * V1 uses a 4-byte header and an 8-bit DATA_LENGTH_MINUS_ONE (max 256 bytes).
 * V2 uses a 5-byte header and a 16-bit length-minus-one for source 00 only.
 * Current V2 maximum is 422 payload bytes (427 total). FPGA checks exact length.
 * HPU source 09 telemetry forwards Phase 1 monitor replies without a new format.
 */
#define CMD_DMA_MAX_PAYLOAD_SIZE  422U
#define CMD_DMA_BUF_SIZE          (5U + CMD_DMA_MAX_PAYLOAD_SIZE)

/* Polling timeout for one MM2S DMA transfer. */
#define CMD_DMA_TIMEOUT           10000000U

/*
 * Telemetry frames are variable length:
 *
 * Telemetry V1: VERSION | TEL_SEQ | TIME16_BE | SOURCE | LEN_M1 | DATA...
 * Telemetry V3: VERSION | TEL_SEQ | TIME32_BE | SOURCE | LEN_M1 | DATA...
 *
 * Examples (V3):
 *   ADC pair sample:       8-byte header + 6-byte payload  = 14 bytes
 *   HPU event:             8-byte header + 5-byte payload  = 13 bytes
 *   HPU write response:    8-byte header + 4-byte payload  = 12 bytes
 *   HPU read response:     8-byte header + 8-byte payload  = 16 bytes
 *
 * S2MM is armed with the full receive-buffer capacity. After TLAST, AXI DMA
 * updates S2MM_LENGTH with the actual number of bytes written.
 */
#define TM_DMA_HEADER_SIZE  6U  /* V1 minimum header */
#define TM_DMA_HEADER_SIZE_V3 8U
#define TM_DMA_BUF_SIZE     64U

/* AXI DMA instances are created and initialized in main.c. */
extern XAxiDma AxiDmaCmd;
extern XAxiDma AxiDmaTm;

static struct udp_pcb *UDP_CMD_PCB = NULL;

/* Aligned buffer for AXI DMA MM2S reads from DDR. */
static u8 CmdDmaTxBuf[CMD_DMA_BUF_SIZE] __attribute__((aligned(64)));
static u8 UdpRxBuf[CMD_DMA_BUF_SIZE];

/* Aligned buffer for AXI DMA S2MM writes to DDR. */
static u8 TmDmaRxBuf[TM_DMA_BUF_SIZE] __attribute__((aligned(64)));

static u8 TmDmaRxInProgress = 0U;
static u32 TmDmaArmCounter = 0U;
static u32 TmDmaBusyPrintCounter = 0U;

#if defined(XPAR_AXI_DMA_TM_BASEADDR)
#define TM_DMA_BASEADDR XPAR_AXI_DMA_TM_BASEADDR
#elif defined(XPAR_AXI_DMA_TM_0_BASEADDR)
#define TM_DMA_BASEADDR XPAR_AXI_DMA_TM_0_BASEADDR
#elif defined(XPAR_XAXIDMA_1_BASEADDR)
#define TM_DMA_BASEADDR XPAR_XAXIDMA_1_BASEADDR
#else
#define TM_DMA_BASEADDR 0x80040000U
#endif

#define TM_DMA_S2MM_DMASR_OFFSET     0x34U
#define TM_DMA_S2MM_LENGTH_OFFSET    0x58U
#define TM_DMA_LENGTH_MASK           0x03FFFFFFU

static u32 ReadTmDmaS2mmStatus(void)
{
    return Xil_In32((UINTPTR)(TM_DMA_BASEADDR + TM_DMA_S2MM_DMASR_OFFSET));
}

static u32 ReadTmDmaS2mmActualLength(void)
{
    return Xil_In32((UINTPTR)(TM_DMA_BASEADDR + TM_DMA_S2MM_LENGTH_OFFSET)) &
           TM_DMA_LENGTH_MASK;
}

static int ShouldPrintTmDebug(u32 Counter)
{
    return ((Counter <= 8U) || ((Counter & 0x3FU) == 0U));
}

static u32 TmFrameCounter = 0U;

/*
 * Telemetry is sent to the latest UDP client that sent us a command.
 * This keeps the PC GUI simple: send command, then receive echo + telemetry
 * on the same UDP socket.
 */
static ip_addr_t LastClientAddr;
static u16_t LastClientPort = 0U;
static u8 HaveLastClient = 0U;

void print_app_header(void)
{
    PHASE2_NO_LOG("\r\n");
    PHASE2_NO_LOG("----- UDP CMD Echo + AXI DMA + Telemetry Server -----\r\n");
    PHASE2_NO_LOG("Listening on UDP port %u\r\n", (unsigned int)UDP_CMD_PORT);
    PHASE2_NO_LOG("CMD packet format:\r\n");
    PHASE2_NO_LOG("  BYTE0 VERSION=0x01, BYTE1 PACK_SEQ, BYTE2 SOURCE_ID, BYTE3 DATA_LENGTH, BYTE4..DATA\r\n");
    PHASE2_NO_LOG("Example SPIKE packet: 01 00 00 02 AA BB CC\r\n");
    PHASE2_NO_LOG("Example ADC3 all-pairs command: 01 00 07 00 FC\r\n");
    PHASE2_NO_LOG("Telemetry frame formats:\r\n");
    PHASE2_NO_LOG("  V1: VERSION | TEL_SEQ | TIME16_BE | SOURCE | DATA_LENGTH | DATA...\r\n");
    PHASE2_NO_LOG("  V3: VERSION | TEL_SEQ | TIME32_BE | SOURCE | DATA_LENGTH | DATA...\r\n");
    PHASE2_NO_LOG("Supported command SOURCE_ID range: 0x00..0x09\r\n");
    PHASE2_NO_LOG("Variable telemetry receive buffer: %u bytes maximum\r\n",
               (unsigned int)TM_DMA_BUF_SIZE);
    PHASE2_NO_LOG("-----------------------------------------------------\r\n");
}

static void PrintCmdBytes(const u8 *DataPtr, u32 Length)
{
    u32 i;

    PHASE2_NO_LOG("CMD bytes: ");
    for (i = 0U; i < Length; i++) {
        PHASE2_NO_LOG("%02X ", DataPtr[i]);
    }
    PHASE2_NO_LOG("\r\n");
}

static int ValidateAndPrintCmdHeader(const u8 *DataPtr, u32 Length)
{
    u8 Version;
    u8 PackSeq;
    u8 SourceId;
    u32 PayloadLength;
    u32 ExpectedTotal;
    u32 HeaderLength;

    if (Length < 5U) {
        PHASE2_NO_LOG("ERROR: CMD packet too short: %lu\r\n",
                   (unsigned long)Length);
        return 0;
    }

    Version = DataPtr[0];
    PackSeq = DataPtr[1];
    SourceId = DataPtr[2];

    if (Version == 0x01U) {
        HeaderLength = 4U;
        PayloadLength = (u32)DataPtr[3] + 1U;

        if (SourceId > 0x09U) {
            PHASE2_NO_LOG("ERROR: Invalid v1 SOURCE_ID=0x%02X\r\n",
                       SourceId);
            return 0;
        }
    }
    else if (Version == 0x02U) {
        if (Length < 6U) {
            PHASE2_NO_LOG("ERROR: CMD v2 header/payload incomplete\r\n");
            return 0;
        }

        if (SourceId != 0x00U) {
            PHASE2_NO_LOG("ERROR: CMD v2 supports Spike Programmer only\r\n");
            return 0;
        }

        HeaderLength = 5U;
        PayloadLength =
            (((u32)DataPtr[3] << 8) | (u32)DataPtr[4]) + 1U;

        if (PayloadLength > CMD_DMA_MAX_PAYLOAD_SIZE) {
            PHASE2_NO_LOG("ERROR: CMD v2 payload exceeds buffer\r\n");
            return 0;
        }
    }
    else {
        PHASE2_NO_LOG("ERROR: Unsupported CMD VERSION=0x%02X\r\n",
                   Version);
        return 0;
    }

    ExpectedTotal = HeaderLength + PayloadLength;

    if (ExpectedTotal != Length) {
        PHASE2_NO_LOG(
            "ERROR: CMD length mismatch. Expected=%lu Actual=%lu\r\n",
            (unsigned long)ExpectedTotal,
            (unsigned long)Length
        );
        return 0;
    }

    PHASE2_NO_LOG(
        "CMD OK: VERSION=0x%02X SEQ=0x%02X SOURCE=0x%02X PAYLOAD=%lu TOTAL=%lu\r\n",
        Version,
        PackSeq,
        SourceId,
        (unsigned long)PayloadLength,
        (unsigned long)Length
    );

    return 1;
}

static void PrintTmFrameInfo(const u8 *DataPtr, u32 Length)
{
    u8 Version;
    u8 TelSeq;
    u32 Timestamp;
    u32 TimestampHigh = 0U;
    u8 SourceId;
    u8 DataLenMinusOne;
    u32 HeaderLength;
    u32 PayloadOffset;
    u32 PayloadLength;
    u32 ExpectedTotal;

    if ((DataPtr == NULL) || (Length < TM_DMA_HEADER_SIZE)) {
        PHASE2_NO_LOG("TM frame too short, Length=%lu\r\n", (unsigned long)Length);
        return;
    }

    Version = DataPtr[0];
    TelSeq = DataPtr[1];

    if (Version == 0x01U) {
        /* Legacy telemetry: 16-bit timestamp and 6-byte header. */
        HeaderLength = TM_DMA_HEADER_SIZE;
        Timestamp = ((u32)DataPtr[2] << 8) | (u32)DataPtr[3];
        SourceId = DataPtr[4];
        DataLenMinusOne = DataPtr[5];
    } else if (Version == 0x03U) {
        /* 1-us telemetry: 32-bit big-endian timestamp and 8-byte header. */
        if (Length < TM_DMA_HEADER_SIZE_V3) {
            PHASE2_NO_LOG("TM V3 frame too short, Length=%lu\r\n",
                       (unsigned long)Length);
            return;
        }
        HeaderLength = TM_DMA_HEADER_SIZE_V3;
        Timestamp = ((u32)DataPtr[2] << 24) |
                    ((u32)DataPtr[3] << 16) |
                    ((u32)DataPtr[4] << 8) |
                    (u32)DataPtr[5];
        SourceId = DataPtr[6];
        DataLenMinusOne = DataPtr[7];
    } else if (Version == 0x04U) {
        if (Length < 12U) return;
        HeaderLength=12U;
        TimestampHigh=wf_be32(DataPtr+2);
        Timestamp=wf_be32(DataPtr+6);
        SourceId=DataPtr[10]; DataLenMinusOne=DataPtr[11];
        PHASE2_NO_LOG("TM V4 TIME64=0x%08lx%08lx TICK_NS=10\\r\\n",
                   (unsigned long)TimestampHigh,(unsigned long)Timestamp);
    } else {
        PHASE2_NO_LOG("TM unsupported VERSION=0x%02X, Length=%lu\r\n",
                   Version, (unsigned long)Length);
        return;
    }

    PayloadOffset = HeaderLength;
    PayloadLength = (u32)DataLenMinusOne + 1U;
    ExpectedTotal = HeaderLength + PayloadLength;

    PHASE2_NO_LOG("TM frame #%lu: LEN=%lu, VERSION=0x%02X, TEL_SEQ=0x%02X, TIME_TICKS=0x%08lX, TICK_NS=%u, SOURCE=0x%02X, DATA_LENGTH=0x%02X\r\n",
               (unsigned long)TmFrameCounter,
               (unsigned long)Length,
               Version,
               TelSeq,
               (unsigned long)Timestamp,
               (unsigned int)((Version == 0x04U) ? 10U : ((Version == 0x03U) ? 1000U : 1000000U)),
               SourceId,
               DataLenMinusOne);

    if (ExpectedTotal != Length) {
        PHASE2_NO_LOG("  WARNING: telemetry length mismatch, header expects %lu bytes\r\n",
                   (unsigned long)ExpectedTotal);
        return;  /* Prevent out-of-bounds payload reads. */
    }

    if (((SourceId >= 0x05U) && (SourceId <= 0x08U)) &&
        (PayloadLength >= 6U)) {
        u8 ChA = DataPtr[PayloadOffset + 0U];
        u16 SampleA = ((u16)DataPtr[PayloadOffset + 1U] << 8) |
                       (u16)DataPtr[PayloadOffset + 2U];
        u8 ChB = DataPtr[PayloadOffset + 3U];
        u16 SampleB = ((u16)DataPtr[PayloadOffset + 4U] << 8) |
                       (u16)DataPtr[PayloadOffset + 5U];

        PHASE2_NO_LOG("  ADC samples: CH%u=0x%04X, CH%u=0x%04X\r\n",
                   (unsigned int)ChA,
                   SampleA,
                   (unsigned int)ChB,
                   SampleB);
    }

    if ((SourceId == 0x09U) && (PayloadLength >= 1U)) {
        u8 HpuType = DataPtr[PayloadOffset];

        if ((HpuType == 0x40U) && (PayloadLength >= 5U)) {
            u32 EventWord = ((u32)DataPtr[PayloadOffset + 1U] << 24) |
                            ((u32)DataPtr[PayloadOffset + 2U] << 16) |
                            ((u32)DataPtr[PayloadOffset + 3U] << 8) |
                            (u32)DataPtr[PayloadOffset + 4U];
            u32 EventAddress = EventWord & 0x000001FFU;

            PHASE2_NO_LOG("  HPU event: RAW=0x%08lX, ADDR9=0x%03lX (%lu)\r\n",
                       (unsigned long)EventWord,
                       (unsigned long)EventAddress,
                       (unsigned long)EventAddress);
        } else if ((HpuType == 0x81U) && (PayloadLength >= 4U)) {
            PHASE2_NO_LOG("  HPU write response: ADDR=0x%02X, AXI_RESP=0x%02X\r\n",
                       DataPtr[PayloadOffset + 1U],
                       DataPtr[PayloadOffset + 2U]);
        } else if ((HpuType == 0x82U) && (PayloadLength >= 8U)) {
            u32 ReadData = ((u32)DataPtr[PayloadOffset + 4U] << 24) |
                           ((u32)DataPtr[PayloadOffset + 5U] << 16) |
                           ((u32)DataPtr[PayloadOffset + 6U] << 8) |
                           (u32)DataPtr[PayloadOffset + 7U];

            PHASE2_NO_LOG("  HPU read response: ADDR=0x%02X, AXI_RESP=0x%02X, DATA=0x%08lX\r\n",
                       DataPtr[PayloadOffset + 1U],
                       DataPtr[PayloadOffset + 2U],
                       (unsigned long)ReadData);
        } else if (HpuType == 0xE0U) {
            PHASE2_NO_LOG("  HPU bridge error response\r\n");
        } else {
            PHASE2_NO_LOG("  HPU payload type: 0x%02X\r\n", HpuType);
        }
    }
}

static int SendCmdPacketToPl(const u8 *DataPtr, u32 Length)
{
    int Status;
    u32 Timeout;
    u32 i;

    if ((DataPtr == NULL) || (Length == 0U) || (Length > CMD_DMA_BUF_SIZE)) {
        PHASE2_NO_LOG("ERROR: Invalid CMD packet length for DMA: %lu\r\n",
                   (unsigned long)Length);
        return XST_FAILURE;
    }

    const u32 CmdStatus = XAxiDma_ReadReg(
        AxiDmaCmd.RegBase, XAXIDMA_SR_OFFSET);

    if (CmdStatus & XAXIDMA_ERR_ALL_MASK)
        return XST_FAILURE;

    if (!(CmdStatus & XAXIDMA_HALTED_MASK) &&
        XAxiDma_Busy(&AxiDmaCmd, XAXIDMA_DMA_TO_DEVICE))
        return XST_FAILURE;

    if (DataPtr != CmdDmaTxBuf) {
        for (i = 0U; i < Length; i++) {
            CmdDmaTxBuf[i] = DataPtr[i];
        }
    }

    /* Make sure the DMA sees the latest CPU-written bytes in DDR. */
    Xil_DCacheFlushRange((UINTPTR)CmdDmaTxBuf, Length);

    Status = XAxiDma_SimpleTransfer(&AxiDmaCmd,
                                    (UINTPTR)CmdDmaTxBuf,
                                    Length,
                                    XAXIDMA_DMA_TO_DEVICE);

    if (Status != XST_SUCCESS) {
        PHASE2_NO_LOG("ERROR: XAxiDma_SimpleTransfer CMD failed, Status=%d\r\n", Status);
        return XST_FAILURE;
    }

    Timeout = CMD_DMA_TIMEOUT;
    while (XAxiDma_Busy(&AxiDmaCmd, XAXIDMA_DMA_TO_DEVICE)) {
        Timeout--;
        if (Timeout == 0U) {
            PHASE2_NO_LOG("ERROR: AXI DMA CMD MM2S timeout\r\n");
            return XST_FAILURE;
        }
    }

    PHASE2_NO_LOG("DMA MM2S sent CMD packet to PL, Length=%lu\r\n",
               (unsigned long)Length);
    return XST_SUCCESS;
}

static int StartTmDmaReceive(void)
{
    int Status;
    u32 i;

    if (TmDmaRxInProgress != 0U) {
        return XST_SUCCESS;
    }

    /*
     * Keep the full variable-length receive buffer cache-safe.
     */
    for (i = 0U; i < TM_DMA_BUF_SIZE; i++) {
        TmDmaRxBuf[i] = 0U;
    }

    Xil_DCacheFlushRange((UINTPTR)TmDmaRxBuf, TM_DMA_BUF_SIZE);
    Xil_DCacheInvalidateRange((UINTPTR)TmDmaRxBuf, TM_DMA_BUF_SIZE);

    TmDmaArmCounter++;

    if (ShouldPrintTmDebug(TmDmaArmCounter)) {
        PHASE2_NO_LOG("[TM DMA] arm request #%lu, buf=0x%08lx, max_len=%lu, DMASR before=0x%08lx\r\n",
                   (unsigned long)TmDmaArmCounter,
                   (unsigned long)((UINTPTR)TmDmaRxBuf),
                   (unsigned long)TM_DMA_BUF_SIZE,
                   (unsigned long)ReadTmDmaS2mmStatus());
    }

    Status = XAxiDma_SimpleTransfer(&AxiDmaTm,
                                    (UINTPTR)TmDmaRxBuf,
                                    TM_DMA_BUF_SIZE,
                                    XAXIDMA_DEVICE_TO_DMA);

    if (Status != XST_SUCCESS) {
        PHASE2_NO_LOG("ERROR: XAxiDma_SimpleTransfer TM S2MM failed, Status=%d\r\n", Status);
        TmDmaRxInProgress = 0U;
        return XST_FAILURE;
    }

    TmDmaRxInProgress = 1U;

    if (ShouldPrintTmDebug(TmDmaArmCounter)) {
        PHASE2_NO_LOG("[TM DMA] armed OK, DMASR after=0x%08lx\r\n",
                   (unsigned long)ReadTmDmaS2mmStatus());
    }

    return XST_SUCCESS;
}

static void SendTelemetryToPc(const u8 *DataPtr, u32 Length)
{
    struct pbuf *PbufPtr;
    err_t Err;

    if ((DataPtr == NULL) || (Length == 0U)) {
        return;
    }

    if ((UDP_CMD_PCB == NULL) || (HaveLastClient == 0U)) {
        /*
         * No PC has sent us a command yet, so we do not know where to send telemetry.
         */
        return;
    }

    PbufPtr = pbuf_alloc(PBUF_TRANSPORT, (u16_t)Length, PBUF_RAM);
    if (PbufPtr == NULL) {
        PHASE2_NO_LOG("[UDP ERROR] pbuf_alloc failed for telemetry\r\n");
        return;
    }

    memcpy(PbufPtr->payload, DataPtr, Length);

    Err = udp_sendto(UDP_CMD_PCB, PbufPtr, &LastClientAddr, LastClientPort);
    if (Err != ERR_OK) {
        PHASE2_NO_LOG("[UDP ERROR] telemetry udp_sendto failed, err=%d\r\n", Err);
    }

    pbuf_free(PbufPtr);
}


/* Phase 2 reliable, sequential uploads over existing V1 DAC source IDs.
 * Upload CRC is IEEE CRC32 over big-endian wire sample bytes. DDR is LE16.
 * Only PS-generated 0x20 descriptors may reach PL. Slots are not recycled
 * until a matching successful coordinated STOP acknowledgement arrives.
 */
static wf_slot WfSlots[32];
static u8 WfPendingOp, WfPendingBank, WfPendingToken, WfPendingArg;
static u8 WfOwnerValid;
static ip_addr_t WfOwnerAddr;
static u16_t WfOwnerPort;
static u8 WfReplySeq;

static int WfOwner(const ip_addr_t *addr,u16_t port)
{
    if (!WfOwnerValid) {
        WfOwnerAddr=*addr; WfOwnerPort=port; WfOwnerValid=1;
    }
    return ip_addr_cmp(&WfOwnerAddr,addr) && WfOwnerPort==port;
}

static void WfAck(u8 source,u8 op,u8 token,u8 arg,u8 status,
                  u32 total,u32 received)
{
    u8 p[32]={0};
    p[0]=4; p[1]=WfReplySeq++; p[10]=source; p[11]=19;
    p[12]=op|0x80; p[13]=token; p[14]=status; p[15]=arg;
    wf_put32(p+20,total); wf_put32(p+24,received);
    wf_put32(p+28,total>=received?total-received:0);
    SendTelemetryToPc(p,sizeof(p));
}

static int WfProcess(const u8 *p,u32 len,const ip_addr_t *addr,u16_t port)
{
    if(len<5 || p[0]!=1 || p[2]<1 || p[2]>4)return 0;
    u8 source=p[2], op=p[4], bank=source-1;
    const u8 *v=p+4; u32 n=len-4;
    if(op<0x20 || op>0x33)return 0;
    u8 arg=n>=2?v[1]:0, token=n>=3?v[2]:0;
    if(!WfOwner(addr,port)){ WfAck(source,op,token,arg,6,0,0); return 1; }
    if(op==0x20){ WfAck(source,op,token,arg,1,0,0); return 1; }
    if(op==0x21 || op==0x22 || op==0x23) {
        if(n!=3 || (op==0x22?arg>=8:arg==0)) {
            WfAck(source,op,token,arg,1,0,0); return 1;
        }
        if(WfPendingOp) {
            /* Never reissue a pending mutating transaction. */
            if(WfPendingOp==op && WfPendingBank==bank &&
               WfPendingToken==token && WfPendingArg==arg)return 1;
            WfAck(source,op,token,arg,2,0,0); return 1;
        }
        if(op==0x23) {
            WfPendingOp=op; WfPendingBank=bank;
            WfPendingToken=token; WfPendingArg=arg;
        }
        if(SendCmdPacketToPl(p,len)!=XST_SUCCESS) {
            /* DMA state may be uncertain. Keep pending stop and all memory. */
            WfAck(source,op,token,arg,5,0,0);
        }
        return 1;
    }
    if(op<0x30 || op>0x33 || arg>=8 || n<3){
        WfAck(source,op,token,arg,1,0,0);return 1;
    }
    wf_slot *s=&WfSlots[8U*bank+arg];
    if(WfPendingOp==0x23 && WfPendingBank==bank && (WfPendingArg&(1U<<arg))){
        WfAck(source,op,token,arg,2,s->samples,s->received);return 1;
    }
    u8 status=0;
    if(op==0x30) {
        if(n!=16 || (v[3]&0xfeU))status=1;
        else {
            u32 period=wf_be32(v+4), count=wf_be32(v+8), crc=wf_be32(v+12);
            u32 bytes=wf_padded_bytes(count);
            if(!bytes || period<160U)status=1;
            else if(s->state==WF_UPLOADING && s->token==token &&
                    s->samples==count && s->period==period &&
                    s->expected_crc==crc && s->loop==v[3]) {}
            else if(s->state!=WF_FREE)status=2;
            else {
                u32 at=wf_allocate(WfSlots,bytes);
                if(!at)status=3;
                else {
                    memset(s,0,sizeof(*s));s->addr=at;s->bytes=bytes;
                    s->samples=count;s->period=period;s->expected_crc=crc;
                    s->crc=0xffffffffU;s->token=token;s->loop=v[3];
                    s->state=WF_UPLOADING;
                }
            }
        }
    } else if(op==0x31) {
        if(n<9 || ((n-7U)&1U) || s->state!=WF_UPLOADING || s->token!=token)status=1;
        else {
            u32 offset=wf_be32(v+3), count=(n-7U)/2U;
            if(offset>s->received || count>s->samples ||
               offset>s->samples-count)status=1;
            else {
                uint16_t *dst=(uint16_t *)(UINTPTR)s->addr;
                if(offset<s->received) {
                    if(count>s->received-offset)status=1;
                    else for(u32 j=0;j<count;j++){
                        uint16_t code=((uint16_t)v[7+2*j]<<8)|v[8+2*j];
                        if(dst[offset+j]!=code){status=4;break;}
                    }
                } else {
                    for(u32 j=0;j<count;j++){
                        u8 hi=v[7+2*j],lo=v[8+2*j];
                        dst[offset+j]=((uint16_t)hi<<8)|lo;
                        s->crc=wf_crc_byte(wf_crc_byte(s->crc,hi),lo);
                    }
                    s->received+=count;
                }
            }
        }
    } else if(op==0x32) {
        if(n!=3 || s->token!=token)status=1;
        else if(s->state==WF_PUBLISHED)status=0; /* lost UDP reply */
        else if(s->state==WF_PENDING || s->state==WF_UNCERTAIN) {
            if(s->state==WF_UNCERTAIN)WfAck(source,op,token,arg,5,s->samples,s->received);
            return 1;
        }
        else if(s->state!=WF_UPLOADING || s->received!=s->samples ||
                (s->crc^0xffffffffU)!=s->expected_crc)status=4;
        else if(WfPendingOp)status=2;
        else {
            /* Initialize padding so complete AXI beats cannot expose stale bytes. */
            memset((void *)(UINTPTR)(s->addr+2U*s->samples),0,s->bytes-2U*s->samples);
            Xil_DCacheFlushRange((UINTPTR)s->addr,s->bytes);
            __asm__ volatile("dsb sy" ::: "memory");
            u8 cmd[20]={1,token,source,15,0x20,arg,token,s->loop};
            wf_put32(cmd+8,s->period);wf_put32(cmd+12,s->addr);wf_put32(cmd+16,s->samples);
            s->state=WF_PENDING;
            WfPendingOp=0x20;WfPendingBank=bank;WfPendingToken=token;WfPendingArg=arg;
            if(SendCmdPacketToPl(cmd,sizeof(cmd))!=XST_SUCCESS) {
                s->state=WF_UNCERTAIN;
                WfAck(source,op,token,arg,5,s->samples,s->received);
            }
            return 1; /* wait for real PL A0 response */
        }
    } else if(op==0x33) {
        if(n!=3)status=1;
        else if(s->state==WF_FREE) {}
        else if(s->state==WF_UPLOADING && s->token==token)memset(s,0,sizeof(*s));
        else status=2;
    }
    WfAck(source,op,token,arg,status,s->samples,s->received);
    return 1;
}

static void WfObserveTm(const u8 *p,u32 len)
{
    if(len!=32 || p[0]!=4 || p[11]!=19 || !WfPendingOp ||
       p[10]!=(u8)(WfPendingBank+1) ||
       p[12]!=(u8)(WfPendingOp|0x80) ||
       p[13]!=WfPendingToken || p[15]!=WfPendingArg)return;
    if(WfPendingOp==0x20) {
        wf_slot *s=&WfSlots[8U*WfPendingBank+WfPendingArg];
        /* A rejected load may already have published a descriptor.
         * Quarantine on failure until explicit STOP succeeds. */
        s->state=p[14]==0?WF_PUBLISHED:WF_UNCERTAIN;
        WfAck(p[10],0x32,p[13],p[15],p[14],s->samples,s->received);
    } else if(WfPendingOp==0x23 && p[14]==0) {
        for(unsigned j=0;j<8;j++)if(WfPendingArg&(1U<<j))
            memset(&WfSlots[8U*WfPendingBank+j],0,sizeof(wf_slot));
    }
    WfPendingOp=0;
}

static void CheckTmDmaReceive(void)
{
    u32 ActualLength;
    u32 StatusReg;

    if (TmDmaRxInProgress == 0U) {
        (void)StartTmDmaReceive();
        return;
    }

    if (XAxiDma_Busy(&AxiDmaTm, XAXIDMA_DEVICE_TO_DMA)) {
        TmDmaBusyPrintCounter++;

        if ((TmDmaBusyPrintCounter <= 10U) ||
            ((TmDmaBusyPrintCounter & 0xFFFFFU) == 0U)) {
            PHASE2_NO_LOG("[TM DMA] still busy, poll=%lu, DMASR=0x%08lx\r\n",
                       (unsigned long)TmDmaBusyPrintCounter,
                       (unsigned long)ReadTmDmaS2mmStatus());
        }

        return;
    }

    StatusReg = ReadTmDmaS2mmStatus();
    ActualLength = ReadTmDmaS2mmActualLength();
    TmDmaRxInProgress = 0U;

    /* DMA has written the telemetry frame into DDR. */
    Xil_DCacheInvalidateRange((UINTPTR)TmDmaRxBuf, TM_DMA_BUF_SIZE);

    if ((ActualLength == 0U) || (ActualLength > TM_DMA_BUF_SIZE)) {
        PHASE2_NO_LOG("ERROR: invalid TM DMA actual length=%lu, DMASR=0x%08lx\r\n",
                   (unsigned long)ActualLength,
                   (unsigned long)StatusReg);
        (void)StartTmDmaReceive();
        return;
    }

    TmFrameCounter++;

    /* Rate-limit diagnostics; the UART-off BSP discards outbyte characters.
     * Formatting still costs CPU time; the Ethernet telemetry path is unchanged. */
    if (ShouldPrintTmDebug(TmFrameCounter)) {
        PHASE2_NO_LOG("[TM DMA] complete, actual_len=%lu, DMASR=0x%08lx\r\n",
                   (unsigned long)ActualLength,
                   (unsigned long)StatusReg);
        PrintTmFrameInfo(TmDmaRxBuf, ActualLength);
    }

    WfObserveTm(TmDmaRxBuf, ActualLength);
    SendTelemetryToPc(TmDmaRxBuf, ActualLength);

    /* Re-arm DMA for the next complete AXI4-Stream frame. */
    (void)StartTmDmaReceive();
}

static void udp_cmd_recv_callback(void *arg,
                                  struct udp_pcb *pcb,
                                  struct pbuf *p,
                                  const ip_addr_t *addr,
                                  u16_t port)
{
    err_t Err;
    u32 Length;

    (void)arg;

    if (p == NULL) {
        return;
    }

    Length = (u32)p->tot_len;

    if ((Length == 0U) || (Length > CMD_DMA_BUF_SIZE)) {
        PHASE2_NO_LOG("ERROR: UDP packet length invalid: %lu\r\n",
                   (unsigned long)Length);
        pbuf_free(p);
        return;
    }

    /*
     * Remember the latest PC endpoint.
     * Telemetry frames will be sent back to this IP/port.
     */
    if (WfOwnerValid && (!ip_addr_cmp(&WfOwnerAddr,addr) || WfOwnerPort!=port)) {
        pbuf_free(p); return; /* single-client Phase 2 waveform session */
    }
    LastClientAddr = *addr;
    LastClientPort = port;
    HaveLastClient = 1U;

    /* pbuf can be chained, so copy it into one linear aligned DMA buffer. */
    pbuf_copy_partial(p, UdpRxBuf, Length, 0);

    PHASE2_NO_LOG("[UDP RX] %lu bytes received from source port %u\r\n",
               (unsigned long)Length,
               (unsigned int)port);

    PrintCmdBytes(UdpRxBuf, Length);
    if (ValidateAndPrintCmdHeader(UdpRxBuf, Length) == 0) {
        pbuf_free(p);
        return;
    }

    if (WfProcess(UdpRxBuf, Length, addr, port)) {
        pbuf_free(p); return;
    }
    /* Legacy loads cannot silently replace a PS-owned DDR descriptor. */
    if (UdpRxBuf[0]==1 && UdpRxBuf[2]>=1 && UdpRxBuf[2]<=4 &&
        UdpRxBuf[4]<=7 &&
        WfSlots[(UdpRxBuf[2]-1U)*8U+UdpRxBuf[4]].state!=WF_FREE) {
        WfAck(UdpRxBuf[2],UdpRxBuf[4],0,UdpRxBuf[4],2,0,0);
        pbuf_free(p); return;
    }
    /* Echo the original UDP payload back to the PC. */
    Err = udp_sendto(pcb, p, addr, port);
    if (Err != ERR_OK) {
        PHASE2_NO_LOG("[UDP ERROR] udp_sendto failed, err=%d\r\n", Err);
    } else {
        PHASE2_NO_LOG("[UDP TX] %lu bytes echoed\r\n", (unsigned long)Length);
    }

    /* Send the full CMD packet to PL. The PL router strips the first 4 bytes. */
    (void)SendCmdPacketToPl(UdpRxBuf, Length);

    pbuf_free(p);
}

int start_application(void)
{
    err_t Err;

    UDP_CMD_PCB = udp_new();
    if (UDP_CMD_PCB == NULL) {
        PHASE2_NO_LOG("[UDP ERROR] udp_new failed\r\n");
        return -1;
    }

    Err = udp_bind(UDP_CMD_PCB, IP_ADDR_ANY, UDP_CMD_PORT);
    if (Err != ERR_OK) {
        PHASE2_NO_LOG("[UDP ERROR] udp_bind failed, err=%d\r\n", Err);
        udp_remove(UDP_CMD_PCB);
        UDP_CMD_PCB = NULL;
        return -2;
    }

    udp_recv(UDP_CMD_PCB, udp_cmd_recv_callback, NULL);

    PHASE2_NO_LOG("[UDP] CMD echo + DMA + TM server started on port %u\r\n",
               (unsigned int)UDP_CMD_PORT);

    /*
     * Arm the telemetry S2MM DMA once with the maximum buffer capacity.
     * TLAST terminates each variable-length telemetry frame.
     */
    (void)StartTmDmaReceive();

    return 0;
}

int transfer_data(void)
{
    /*
     * UDP raw API packets are handled by udp_cmd_recv_callback().
     * Telemetry S2MM DMA is polled here.
     */
    CheckTmDmaReceive();

    return 0;
}