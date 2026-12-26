import type { D1Database, ForwardableEmailMessage } from '@cloudflare/workers-types';
import PostalMime from 'postal-mime';
import { saveNictDailyReport } from './nict-mail-store.ts';
import {
  NICT_MAIL_MAX_BYTES,
  isFastmailSenderVerification,
  normalizeNictDailyMail,
  normalizeNictRegistrationMail,
  parseNictEnrollmentForward,
} from './providers/nict-mail.ts';

export interface NictMailEnv {
  MODE?: string;
  DB?: D1Database;
  PIXOVUE_NICT_MAIL_ENABLED?: string;
  PIXOVUE_NICT_MAIL_RECIPIENT?: string;
  PIXOVUE_NICT_MAIL_ENROLLMENT_ENABLED?: string;
  PIXOVUE_NICT_MAIL_ENROLLMENT_FORWARD?: string;
}

async function readRawMessage(message: ForwardableEmailMessage): Promise<Uint8Array | null> {
  const bytes = new Uint8Array(message.rawSize);
  const reader = message.raw.getReader();
  let length = 0;
  try {
    for (;;) {
      const chunk = await reader.read();
      if (chunk.done) return length === bytes.length ? bytes : null;
      if (length + chunk.value.byteLength > bytes.length) {
        await reader.cancel();
        return null;
      }
      bytes.set(chunk.value,length);
      length += chunk.value.byteLength;
    }
  } finally {
    reader.releaseLock();
  }
}

export async function receiveNictDailyMail(message: ForwardableEmailMessage, env: NictMailEnv, now: number): Promise<void> {
  const recipient = env.PIXOVUE_NICT_MAIL_RECIPIENT?.trim().toLowerCase();
  if (env.MODE !== 'live' || env.PIXOVUE_NICT_MAIL_ENABLED !== 'true' || !recipient
    || message.to.toLowerCase() !== recipient) {
    message.setReject('Recipient unavailable');
    return;
  }
  const enrollmentForward = env.PIXOVUE_NICT_MAIL_ENROLLMENT_ENABLED === 'true'
    ? parseNictEnrollmentForward(env.PIXOVUE_NICT_MAIL_ENROLLMENT_FORWARD,now) : null;
  if(!env.DB&&!enrollmentForward){message.setReject('Recipient unavailable');return;}
  if (!Number.isSafeInteger(message.rawSize) || message.rawSize < 1 || message.rawSize > NICT_MAIL_MAX_BYTES) {
    message.setReject('Message not accepted');
    return;
  }

  let parsed;
  try {
    const raw = await readRawMessage(message);
    if (!raw) {
      message.setReject('Invalid message length');
      return;
    }
    parsed = await PostalMime.parse(raw,{ maxNestingDepth: 6, maxHeadersSize: 16 * 1024 });
  } catch {
    message.setReject('Invalid message format');
    return;
  }
  const types = parsed.headers.filter(({key}) => key === 'content-type');
  const contentType=types[0]?.value??'';
  const supportedText=/^text\/plain(?:\s*;|$)/i.test(contentType)||/^multipart\/alternative(?:\s*;|$)/i.test(contentType);
  if (types.length !== 1 || !supportedText || parsed.attachments.length) {
    message.setReject('Unsupported report format');
    return;
  }

  const input={
    envelope: { from: message.from, to: message.to, rawSize: message.rawSize },
    headers: parsed.headers.map(({key,value}) => ({name:key,value:key==='from'?parsed.from?.address??'':value})),
    subject: parsed.subject,
    textBody: parsed.text,
  };
  const policy={recipients:[recipient],senderDomains:['sg-p.jp']};
  if(normalizeNictRegistrationMail(input,policy)){
    if(!enrollmentForward){message.setReject('Enrollment forwarding unavailable');return;}
    await message.forward(enrollmentForward.to);
    console.log('nict_mail_enrollment_forward',{kind:'nict-registration'});
    return;
  }
  if(isFastmailSenderVerification(input,[recipient])){
    if(!enrollmentForward?.allowFastmail){message.setReject('Fastmail verification forwarding unavailable');return;}
    await message.forward(enrollmentForward.to);
    console.log('nict_mail_enrollment_forward',{kind:'fastmail-verification'});
    return;
  }
  if(!env.DB){message.setReject('Recipient unavailable');return;}
  const receipt = normalizeNictDailyMail(input,policy,now);
  if (!receipt) {
    message.setReject('Unable to verify NICT daily report');
    return;
  }
  const saved = await saveNictDailyReport(env.DB,receipt);
  console.log('nict_daily_mail', { status: saved ? 'saved' : 'already_current' });
}
